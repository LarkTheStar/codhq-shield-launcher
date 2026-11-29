#include "std_include.hpp"
#include "zip_archive.hpp"
#include <zlib.h>
#include <algorithm>
#include <cstddef>
#include <fstream>

namespace fs = std::filesystem;

namespace zip {
    namespace {
        uint16_t le16(const uint8_t* at) {
            return static_cast<uint16_t>(at[0] | at[1] << 8);
        }

        uint32_t le32(const uint8_t* at) {
            return le16(at) | static_cast<uint32_t>(le16(at + 2)) << 16;
        }

        std::string quote(const std::string& text) {
            return "\"" + text + "\"";
        }
    }

    bool safe_path(const std::string& name) {
        if (name.empty())
            return false;
        if (name[0] == '/' || name[0] == '\\' || name.find(':') != std::string::npos)
            return false;

        size_t start = 0;
        while (start <= name.size()) {
            size_t slash = name.find_first_of("/\\", start);
            std::string part = name.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            if (part.empty() || part == "." || part == "..")
                return false;
            // a name Windows would turn into a device or strip: refuse rather than guess
            if (part.find_first_of("\"<>|?*") != std::string::npos)
                return false;
            if (!part.empty() && (part.back() == ' ' || part.back() == '.'))
                return false;
            if (slash == std::string::npos)
                break;
            start = slash + 1;
        }
        return true;
    }

    bool open(const fs::path& archive, std::vector<uint8_t>& data, std::vector<entry>& entries,
        std::string& error, const limits& limited) {
        entries.clear();

        std::ifstream file(archive, std::ios::binary);
        if (!file) {
            error = "Couldn't read " + archive.filename().string() + ".";
            return false;
        }
        data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        if (data.size() < 22) {
            error = "The archive is empty or too small to be a zip.";
            return false;
        }

        // the end record sits in the last 64 KB, its comment can be that long
        size_t end = std::string::npos;
        const size_t lowest = data.size() > 22 + 0xFFFF ? data.size() - 22 - 0xFFFF : 0;
        for (size_t at = data.size() - 22;; --at) {
            if (le32(&data[at]) == 0x06054b50) {
                end = at;
                break;
            }
            if (at == lowest)
                break;
        }
        if (end == std::string::npos) {
            error = "The end of the zip's directory wasn't found: the archive is corrupt or only partly downloaded.";
            return false;
        }

        const uint16_t count = le16(&data[end + 10]);
        const uint32_t offset = le32(&data[end + 16]);
        if (count == 0xFFFF || offset == 0xFFFFFFFF) {
            error = "The archive is a zip64, which isn't supported.";
            return false;
        }
        if (count > limited.max_entries) {
            error = "The archive lists " + std::to_string(count) + " entries, more than the " +
                std::to_string(limited.max_entries) + " a mod may have.";
            return false;
        }

        size_t at = offset;
        uint64_t total = 0;
        for (uint16_t i = 0; i < count; ++i) {
            if (at + 46 > data.size() || le32(&data[at]) != 0x02014b50) {
                error = "The zip's directory is truncated or corrupt.";
                return false;
            }

            entry item;
            item.method = le16(&data[at + 10]);
            item.crc = le32(&data[at + 16]);
            item.packed = le32(&data[at + 20]);
            item.size = le32(&data[at + 24]);
            const uint16_t name_length = le16(&data[at + 28]);
            const uint16_t extra_length = le16(&data[at + 30]);
            const uint16_t comment_length = le16(&data[at + 32]);
            item.header = le32(&data[at + 42]);
            if (name_length == 0 || name_length > limited.max_name || at + 46 + name_length > data.size()) {
                error = "The zip has an entry without a usable name.";
                return false;
            }

            item.name.assign(reinterpret_cast<const char*>(&data[at + 46]), name_length);
            std::replace(item.name.begin(), item.name.end(), '\\', '/');
            at += 46 + name_length + extra_length + comment_length;

            if (!item.name.empty() && item.name.back() == '/')
                continue; // a folder
            if (!safe_path(item.name)) {
                error = "The archive has an unsafe path: " + quote(item.name) +
                    ". It would be written outside the mods folder, so it was refused.";
                return false;
            }
            if (item.name.rfind("__MACOSX/", 0) == 0 || item.name == ".DS_Store" || item.name == "Thumbs.db")
                continue; // what a zip made on a Mac carries along

            if (item.size > limited.max_entry) {
                error = quote(item.name) + " is " + std::to_string(item.size) + " bytes, more than a mod may hold.";
                return false;
            }
            if (item.method != 0 && item.method != 8) {
                error = quote(item.name) + " uses a compression method (" + std::to_string(item.method) +
                    ") that isn't supported; repack the mod as a normal zip.";
                return false;
            }
            if (item.method == 8) {
                if (item.packed == 0 && item.size > 0) {
                    error = quote(item.name) + " is malformed: it says it has data but stores none.";
                    return false;
                }
                if (item.packed > 0 && item.size / std::max<uint64_t>(item.packed, 1) > limited.max_ratio) {
                    error = quote(item.name) + " unpacks to far more than it holds (a zip bomb), so the archive was refused.";
                    return false;
                }
            }
            else if (item.packed != item.size) {
                error = quote(item.name) + " is malformed: a stored entry's sizes differ.";
                return false;
            }

            total += item.size;
            if (total > limited.max_total) {
                error = "The archive unpacks to more than " + std::to_string(limited.max_total / (1024 * 1024)) +
                    " MB, so it was refused.";
                return false;
            }

            entries.push_back(std::move(item));
        }

        if (entries.empty()) {
            error = "The archive has no files to install.";
            return false;
        }

        error.clear();
        return true;
    }

    bool read(const std::vector<uint8_t>& data, const entry& item, std::vector<uint8_t>& bytes, std::string& error) {
        error = "Couldn't unpack " + quote(item.name) + ".";
        if (item.header + 30 > data.size() || le32(&data[item.header]) != 0x04034b50)
            return false;

        const uint64_t start = item.header + 30 + le16(&data[item.header + 26]) + le16(&data[item.header + 28]);
        if (start > data.size() || item.packed > data.size() - start)
            return false;

        if (item.method == 0) {
            if (item.packed != item.size)
                return false;
            const auto first = data.begin() + static_cast<std::ptrdiff_t>(start);
            bytes.assign(first, first + static_cast<std::ptrdiff_t>(item.size));
        }
        else {
            // the limits cap an entry at 512 MB, well inside zlib's 32 bit fields
            bytes.assign(static_cast<size_t>(item.size), 0);
            z_stream stream = {};
            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
                return false;
            stream.next_in = const_cast<Bytef*>(&data[start]);
            stream.avail_in = static_cast<uInt>(item.packed);
            stream.next_out = bytes.data();
            stream.avail_out = static_cast<uInt>(bytes.size());
            const int result = item.size ? inflate(&stream, Z_FINISH) : Z_STREAM_END;
            const uLong produced = stream.total_out;
            inflateEnd(&stream);
            if (result != Z_STREAM_END || produced != item.size) {
                error = quote(item.name) + " is corrupt: it doesn't unpack to the size the zip says.";
                return false;
            }
        }

        if (crc32(0, bytes.data(), static_cast<uInt>(bytes.size())) != item.crc) {
            error = quote(item.name) + " is corrupt: its checksum doesn't match.";
            return false;
        }

        error.clear();
        return true;
    }

    bool extract(const fs::path& archive, const fs::path& folder, std::string& error, const limits& limited) {
        std::vector<uint8_t> data;
        std::vector<entry> entries;
        if (!open(archive, data, entries, error, limited))
            return false;

        std::error_code ec;
        fs::create_directories(folder, ec);
        if (ec) {
            error = "Couldn't create " + folder.string() + ": " + ec.message();
            return false;
        }

        std::vector<uint8_t> bytes;
        for (const auto& item : entries) {
            if (!read(data, item, bytes, error))
                return false;

            // safe_path refused anything absolute, with "..", or with an empty part, so the
            // name is already a plain relative path
            const fs::path path = folder / fs::path(item.name);

            fs::create_directories(path.parent_path(), ec);
            if (ec) {
                error = "Couldn't create " + path.parent_path().string() + ": " + ec.message();
                return false;
            }

            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!bytes.empty())
                out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out.good()) {
                error = "Couldn't write " + path.filename().string() + " (is the game or another program using it?).";
                return false;
            }
        }

        error.clear();
        return true;
    }
}
