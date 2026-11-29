#include "std_include.hpp"
#include "mods.hpp"
#include "zip_archive.hpp"
#include "../launcher_main/launcher_actions.hpp"
#include <algorithm>
#include <ctime>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace mods {
    namespace {
        constexpr const char* metadata_file = "mods.json";
        // what a zip made on a Mac, or Windows itself, leaves lying around
        bool ignored_name(const std::string& name) {
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(::tolower(c)); });
            return lower == ".ds_store" || lower == "thumbs.db" || lower == "desktop.ini" ||
                lower.rfind("__macosx/", 0) == 0 || lower.rfind(".codhq-", 0) == 0;
        }

        std::string sanitize(std::string name) {
            static const std::string reserved = "<>:\"/\\|?*";
            for (auto& c : name) {
                if (static_cast<unsigned char>(c) < 0x20 || reserved.find(c) != std::string::npos)
                    c = '_';
            }
            while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
                name.pop_back();
            while (!name.empty() && name.front() == ' ')
                name.erase(name.begin());
            if (name.size() > 64)
                name.resize(64);
            return name;
        }

        std::string now() {
            std::time_t seconds = std::time(nullptr);
            std::tm local = {};
            localtime_s(&local, &seconds);
            char text[32] = {};
            std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S", &local);
            return text;
        }

        struct meta {
            std::string name;
            std::string source;
            std::string installed_at;
        };

        fs::path metadata_path() {
            return launcher::launcher_dir() / metadata_file;
        }

        std::map<std::string, meta> load_meta() {
            std::map<std::string, meta> result;

            std::ifstream file(metadata_path(), std::ios::binary);
            if (!file)
                return result;

            rapidjson::Document doc;
            const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            doc.Parse(json.c_str());
            if (doc.HasParseError() || !doc.IsObject())
                return result; // a broken file never hides the mods themselves

            for (auto it = doc.MemberBegin(); it != doc.MemberEnd(); ++it) {
                if (!it->value.IsObject())
                    continue;
                auto text = [&](const char* key) {
                    return it->value.HasMember(key) && it->value[key].IsString() ? it->value[key].GetString() : "";
                };
                result[it->name.GetString()] = { text("name"), text("source"), text("installedAt") };
            }
            return result;
        }

        void save_meta(const std::map<std::string, meta>& values) {
            rapidjson::StringBuffer buffer;
            rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
            writer.StartObject();
            for (const auto& [id, value] : values) {
                writer.Key(id.c_str());
                writer.StartObject();
                writer.Key("name");
                writer.String(value.name.c_str());
                writer.Key("source");
                writer.String(value.source.c_str());
                writer.Key("installedAt");
                writer.String(value.installed_at.c_str());
                writer.EndObject();
            }
            writer.EndObject();

            std::error_code ec;
            fs::create_directories(metadata_path().parent_path(), ec);
            std::ofstream file(metadata_path(), std::ios::binary | std::ios::trunc);
            if (!file)
                return;
            file.write(buffer.GetString(), static_cast<std::streamsize>(buffer.GetSize()));
        }

        entry describe(const fs::path& folder, bool enabled, const std::map<std::string, meta>& values) {
            entry item;
            item.id = folder.filename().string();
            item.enabled = enabled;

            std::error_code ec;
            try {
                for (const auto& file : fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec)) {
                    std::error_code size_error;
                    if (!file.is_regular_file(size_error))
                        continue;
                    ++item.files;
                    item.size += fs::file_size(file.path(), size_error);
                }
            }
            catch (const std::exception&) {
            }

            auto found = values.find(item.id);
            item.name = found != values.end() && !found->second.name.empty() ? found->second.name : item.id;
            if (found != values.end()) {
                item.source = found->second.source;
                item.installed_at = found->second.installed_at;
            }
            return item;
        }

    }

    fs::path mods_dir() {
        return launcher::game_dir() / "project-bo4" / "mods";
    }

    fs::path disabled_dir() {
        return launcher::game_dir() / "project-bo4" / "mods-disabled";
    }

    bool valid_id(const std::string& id) {
        if (id.empty() || id.size() > 64 || id == "." || id == "..")
            return false;
        if (id.front() == ' ' || id.front() == '.' || id.back() == ' ' || id.back() == '.')
            return false;
        return id.find_first_of("<>:\"/\\|?*") == std::string::npos &&
            std::none_of(id.begin(), id.end(), [](unsigned char c) { return c < 0x20; });
    }

    result list() {
        result answer(true);
        if (launcher::game_dir().empty()) {
            answer.ok = false;
            answer.error = "BlackOps4.exe was not found, put the launcher in the game folder (project-bo4/launcher).";
            return answer;
        }

        const auto values = load_meta();
        std::error_code ec;
        for (const auto& [folder, enabled] : { std::pair{ mods_dir(), true }, std::pair{ disabled_dir(), false } }) {
            for (const auto& item : fs::directory_iterator(folder, fs::directory_options::skip_permission_denied, ec)) {
                const std::string name = item.path().filename().string();
                if (!item.is_directory(ec) || name.empty() || name[0] == '.')
                    continue;
                answer.mods.push_back(describe(item.path(), enabled, values));
            }
        }

        std::sort(answer.mods.begin(), answer.mods.end(), [](const entry& a, const entry& b) {
            const std::string left = a.name.empty() ? a.id : a.name;
            const std::string right = b.name.empty() ? b.id : b.name;
            return _stricmp(left.c_str(), right.c_str()) < 0;
        });
        return answer;
    }

    result install(const fs::path& archive) {
        const fs::path game = launcher::game_dir();
        if (game.empty())
            return result(false, "BlackOps4.exe was not found, put the launcher in the game folder (project-bo4/launcher).");

        std::vector<uint8_t> data;
        std::vector<zip::entry> items;
        std::string error;
        if (!zip::open(archive, data, items, error))
            return result(false, error);

        // one wrapper folder ("MyMod/...") is the mod's own folder; files at the root are the mod
        std::string wrapper;
        bool single_folder = true;
        for (const auto& item : items) {
            if (ignored_name(item.name))
                continue;
            const size_t slash = item.name.find('/');
            if (slash == std::string::npos) {
                single_folder = false;
                break;
            }
            const std::string first = item.name.substr(0, slash);
            if (wrapper.empty())
                wrapper = first;
            else if (wrapper != first) {
                single_folder = false;
                break;
            }
        }

        const std::string display = single_folder && !wrapper.empty() ? wrapper : archive.stem().string();
        const std::string id = sanitize(display);
        if (!valid_id(id))
            return result(false, "The archive's name can't be used as a mod folder. Rename the zip and try again.");

        std::error_code ec;
        if (fs::exists(mods_dir() / id) || fs::exists(disabled_dir() / id))
            return result(false, "\"" + id + "\" is already installed. Remove it first, or rename the zip.");

        // unpack beside the library, then move it in: a bad archive never leaves half a mod
        const fs::path staging = mods_dir() / (".codhq-staging-" + std::to_string(GetCurrentProcessId()) + "-" +
            std::to_string(GetTickCount64()));
        fs::remove_all(staging, ec);
        if (!zip::extract(archive, staging, error)) {
            fs::remove_all(staging, ec);
            return result(false, error);
        }

        const fs::path source = single_folder && !wrapper.empty() ? staging / fs::path(wrapper) : staging;
        if (!fs::is_directory(source, ec)) {
            fs::remove_all(staging, ec);
            return result(false, "The archive has no folder to install.");
        }

        const fs::path target = mods_dir() / id;
        fs::rename(source, target, ec);
        if (ec) {
            const std::string reason = ec.message();
            fs::remove_all(staging, ec);
            return result(false, "Couldn't put the mod into " + mods_dir().string() + ": " + reason);
        }
        fs::remove_all(staging, ec);

        auto values = load_meta();
        values[id] = { display, archive.filename().string(), now() };
        save_meta(values);

        result answer = list();
        answer.id = id;
        return answer;
    }

    result toggle(const std::string& id) {
        if (!valid_id(id))
            return result(false, "That mod's name can't be used as a folder.");

        std::error_code ec;
        const fs::path enabled = mods_dir() / id;
        const fs::path disabled = disabled_dir() / id;

        fs::path from;
        fs::path to;
        if (fs::is_directory(enabled, ec)) {
            from = enabled;
            to = disabled;
        }
        else if (fs::is_directory(disabled, ec)) {
            from = disabled;
            to = enabled;
        }
        else {
            return result(false, "\"" + id + "\" isn't installed any more.");
        }

        fs::create_directories(to.parent_path(), ec);
        fs::rename(from, to, ec);
        if (ec) {
            return result(false, "Couldn't switch \"" + id + "\": " + ec.message() + ". Close the game and try again.");
        }

        result answer = list();
        answer.id = id;
        return answer;
    }

    result remove(const std::string& id) {
        if (!valid_id(id))
            return result(false, "That mod's name can't be used as a folder.");

        std::error_code ec;
        bool found = false;
        for (const fs::path& folder : { mods_dir() / id, disabled_dir() / id }) {
            if (!fs::is_directory(folder, ec))
                continue;
            fs::remove_all(folder, ec);
            if (ec)
                return result(false, "Couldn't remove \"" + id + "\": " + ec.message() + ". Close the game and try again.");
            found = true;
        }
        if (!found)
            return result(false, "\"" + id + "\" isn't installed any more.");

        auto values = load_meta();
        if (values.erase(id) > 0)
            save_meta(values);

        result answer = list();
        answer.id = id;
        return answer;
    }
}
