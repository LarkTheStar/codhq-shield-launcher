#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// In-process ZIP reading for mods: the central directory, stored (method 0) and deflated
// (method 8) entries, every one checked against its CRC. No external process, no PowerShell,
// no zip64. An archive is treated as hostile: size and ratio limits stop zip bombs and paths
// that would land outside the target folder are refused before anything is written.
namespace zip {
    struct limits {
        size_t max_entries = 4096;
        uint64_t max_entry = 512ull * 1024 * 1024;
        uint64_t max_total = 4ull * 1024 * 1024 * 1024;
        // uncompressed / compressed for a deflated entry; a mod is text, maps and scripts
        uint32_t max_ratio = 250;
        size_t max_name = 512;
    };

    struct entry {
        std::string name;
        uint16_t method = 0;
        uint32_t crc = 0;
        uint64_t packed = 0;
        uint64_t size = 0;
        uint64_t header = 0;
    };

    // a relative path inside the archive: no drive, no leading slash, no "." or ".." part
    bool safe_path(const std::string& name);

    // reads the archive into memory and lists its files; writes nothing
    bool open(const std::filesystem::path& archive, std::vector<uint8_t>& data,
        std::vector<entry>& entries, std::string& error, const limits& limits = {});

    // one entry's bytes, its CRC checked against the central directory
    bool read(const std::vector<uint8_t>& data, const entry& item, std::vector<uint8_t>& bytes, std::string& error);

    // unpacks the given entries (or all of them when empty) into folder, which is created
    bool extract(const std::filesystem::path& archive, const std::filesystem::path& folder,
        std::string& error, const limits& limits = {});
}
