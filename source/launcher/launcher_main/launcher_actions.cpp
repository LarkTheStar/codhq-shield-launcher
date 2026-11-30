#include "std_include.hpp"
#include "launcher_actions.hpp"
#include "utils.hpp"
#include "debugging/serverlog.hpp"
#include "../launcher_funcs/dll_loading.hpp"
#include "../launcher_funcs/json_utils.hpp"
#include <algorithm>
#include <charconv>

namespace fs = std::filesystem;

namespace launcher {
    namespace {
        fs::path launcher_config_path() {
            return launcher_dir() / "launcher-config.json";
        }

        bool read_json(const fs::path& path, rapidjson::Document& doc) {
            std::ifstream file(path, std::ios::binary);
            if (!file)
                return false;

            std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            doc.Parse(json.c_str());
            return !doc.HasParseError() && doc.IsObject();
        }

        bool write_json(const fs::path& path, const rapidjson::Document& doc) {
            rapidjson::StringBuffer buffer;
            rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
            doc.Accept(writer);

            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            if (!file)
                return false;

            file.write(buffer.GetString(), buffer.GetSize());
            return file.good();
        }

        // sets section.key in launcher-config.json, keeping everything else in it; fill writes the value
        void save_launcher_entry(const char* section, const char* key,
            const std::function<void(rapidjson::Value&, rapidjson::Document::AllocatorType&)>& fill) {
            rapidjson::Document doc;
            if (!read_json(launcher_config_path(), doc))
                doc.SetObject();

            auto& allocator = doc.GetAllocator();
            if (!doc.HasMember(section) || !doc[section].IsObject()) {
                doc.RemoveMember(section);
                doc.AddMember(rapidjson::Value(section, allocator), rapidjson::Value(rapidjson::kObjectType), allocator);
            }

            auto& object = doc[section];
            rapidjson::Value value;
            fill(value, allocator);

            if (object.HasMember(key))
                object[key] = value;
            else
                object.AddMember(rapidjson::Value(key, allocator), value, allocator);

            write_json(launcher_config_path(), doc);
        }

        template <typename T>
        void save_launcher_value(const char* section, const char* key, T value) {
            save_launcher_entry(section, key, [value](rapidjson::Value& out, rapidjson::Document::AllocatorType&) { out = value; });
        }

        void flatten(const rapidjson::Value& object, std::vector<std::string>& path, std::vector<config_entry>& entries) {
            for (auto it = object.MemberBegin(); it != object.MemberEnd(); ++it) {
                path.push_back(it->name.GetString());
                const auto& value = it->value;

                if (value.IsObject())
                    flatten(value, path, entries);
                else if (value.IsBool())
                    entries.push_back({ path, "bool", value.GetBool() ? "true" : "false" });
                else if (value.IsInt64())
                    entries.push_back({ path, "int", std::to_string(value.GetInt64()) });
                else if (value.IsUint64())
                    entries.push_back({ path, "int", std::to_string(value.GetUint64()) });
                else if (value.IsDouble())
                    entries.push_back({ path, "double", std::to_string(value.GetDouble()) });
                else if (value.IsString())
                    entries.push_back({ path, "string", value.GetString() });

                path.pop_back();
            }
        }

        rapidjson::Value* find_entry(rapidjson::Document& doc, const std::vector<std::string>& path) {
            rapidjson::Value* current = &doc;
            for (const auto& part : path) {
                if (!current->IsObject() || !current->HasMember(part.c_str()))
                    return nullptr;
                current = &(*current)[part.c_str()];
            }
            return current;
        }

        bool set_entry(rapidjson::Value& target, const config_entry& entry, rapidjson::Document::AllocatorType& allocator) {
            const std::string& text = entry.value;

            if (entry.type == "bool") {
                target.SetBool(text == "true");
            }
            else if (entry.type == "int") {
                const char* end = text.data() + text.size();
                if (!text.empty() && text[0] == '-') {
                    int64_t number = 0;
                    auto result = std::from_chars(text.data(), end, number);
                    if (result.ec != std::errc() || result.ptr != end)
                        return false;
                    target.SetInt64(number);
                }
                else {
                    uint64_t number = 0;
                    auto result = std::from_chars(text.data(), end, number);
                    if (result.ec != std::errc() || result.ptr != end)
                        return false;

                    if (number <= static_cast<uint64_t>(INT64_MAX))
                        target.SetInt64(static_cast<int64_t>(number));
                    else
                        target.SetUint64(number);
                }
            }
            else if (entry.type == "double") {
                try {
                    size_t used = 0;
                    double number = std::stod(text, &used);
                    if (used != text.size())
                        return false;
                    target.SetDouble(number);
                }
                catch (const std::exception&) {
                    return false;
                }
            }
            else if (entry.type == "string") {
                target.SetString(text.c_str(), static_cast<rapidjson::SizeType>(text.size()), allocator);
            }

            return true;
        }

        std::string join_path(const std::vector<std::string>& path) {
            std::string joined;
            for (const auto& part : path)
                joined += (joined.empty() ? "" : ".") + part;
            return joined;
        }

        std::string read_string(const rapidjson::Value& object, const char* key, const std::string& fallback) {
            return object.HasMember(key) && object[key].IsString() ? object[key].GetString() : fallback;
        }

        int read_int(const rapidjson::Value& object, const char* key, int fallback) {
            return object.HasMember(key) && object[key].IsInt() ? object[key].GetInt() : fallback;
        }

        bool read_bool(const rapidjson::Value& object, const char* key, bool fallback) {
            return object.HasMember(key) && object[key].IsBool() ? object[key].GetBool() : fallback;
        }

        void write_member(rapidjson::Value& object, const char* key, rapidjson::Value value, rapidjson::Document::AllocatorType& allocator) {
            if (object.HasMember(key))
                object[key] = value;
            else
                object.AddMember(rapidjson::Value(key, allocator), value, allocator);
        }

        std::string wide_to_utf8(const std::wstring& text) {
            int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            std::string narrow(size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), narrow.data(), size, nullptr, nullptr);
            return narrow;
        }

        std::string display_path(const fs::path& path) {
            return wide_to_utf8(fs::path(path).make_preferred().wstring());
        }

        // error_code messages come back in the system code page, the page wants utf-8
        std::string describe_error(const std::error_code& error) {
            std::string message = error.message();
            int size = MultiByteToWideChar(CP_ACP, 0, message.data(), static_cast<int>(message.size()), nullptr, 0);
            std::wstring wide(size, L'\0');
            MultiByteToWideChar(CP_ACP, 0, message.data(), static_cast<int>(message.size()), wide.data(), size);

            std::string text = wide_to_utf8(wide);
            text.erase(text.find_last_not_of(" \r\n") + 1);
            return text + " (error " + std::to_string(error.value()) + ")";
        }

        std::string file_warning(const std::string& what, const fs::path& path, const std::error_code& error) {
            return what + ": " + display_path(path) + "\n" + describe_error(error);
        }

        std::vector<std::string> copy_lpc_folder(const fs::path& game) {
            // a missing game dir is reported by the launch checks that follow
            if (game.empty())
                return {};

            const fs::path source = game / "project-bo4" / "launcher" / "LPC";
            if (!fs::exists(source))
                return { "LPC folder not found: " + display_path(source) };

            std::vector<std::string> warnings;
            for (const auto& failure : utils::syncDirectory(source, game / "LPC"))
                warnings.push_back(file_warning("LPC copy failed", failure.path, failure.error));
            return warnings;
        }

        std::string extraction_error(DllLoading::Result result, const std::error_code& copy_error) {
            switch (result) {
            case DllLoading::Result::FileNotFound:
                return "Required files not found! Make sure XInput9_1_0.dll exists in the launcher directory.";
            case DllLoading::Result::InvalidGamePath:
                return "BlackOps4.exe not found! Make sure the launcher shortcut is in the game directory.";
            case DllLoading::Result::CopyError:
                return "Failed to copy XInput9_1_0.dll into the game directory:\n" + describe_error(copy_error);
            default:
                return "Unknown error occurred while preparing files.";
            }
        }
    }

    fs::path launcher_dir() {
        wchar_t buffer[MAX_PATH];
        GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        return fs::path(buffer).parent_path();
    }

    fs::path game_dir() {
        fs::path dir = launcher_dir();
        if (fs::exists(dir / "BlackOps4.exe"))
            return dir;

        fs::path up = dir.parent_path().parent_path();
        return fs::exists(up / "BlackOps4.exe") ? up : fs::path();
    }

    settings load_settings() {
        settings result;

        rapidjson::Document doc;
        if (!read_json(launcher_config_path(), doc))
            return result;

        if (doc.HasMember("audio") && doc["audio"].IsObject() && doc["audio"].HasMember("volume") && doc["audio"]["volume"].IsInt())
            result.volume = std::clamp(doc["audio"]["volume"].GetInt(), 0, 100);

        if (doc.HasMember("launcher") && doc["launcher"].IsObject() && doc["launcher"].HasMember("closeLauncherOnPlay") && doc["launcher"]["closeLauncherOnPlay"].IsBool())
            result.close_on_play = doc["launcher"]["closeLauncherOnPlay"].GetBool();

        // anything we do not know is our own art, so a hand-edited name cannot leave the page blank
        if (doc.HasMember("launcher") && doc["launcher"].IsObject() && doc["launcher"].HasMember("background") && doc["launcher"]["background"].IsString())
            result.background = std::string(doc["launcher"]["background"].GetString()) == "classic" ? "classic" : "operator";

        return result;
    }

    void save_volume(int volume) {
        save_launcher_value("audio", "volume", std::clamp(volume, 0, 100));
    }

    void save_close_on_play(bool close_on_play) {
        save_launcher_value("launcher", "closeLauncherOnPlay", close_on_play);
    }

    void save_background(const std::string& background) {
        save_launcher_entry("launcher", "background", [&](rapidjson::Value& out, rapidjson::Document::AllocatorType& allocator) {
            out.SetString(background.c_str(), static_cast<rapidjson::SizeType>(background.size()), allocator);
        });
    }

    // battle.net's launch options of BO4, the game reads its language from here
    constexpr const wchar_t* launch_options_key = L"Software\\Blizzard Entertainment\\Battle.net\\Launch Options\\VIPR";

    // the languages battle.net offers for BO4
    constexpr const char* game_languages[] = { "enUS", "frFR", "deDE", "itIT", "esES", "jaJP", "ruRU", "koKR", "ptBR", "esMX", "zhTW", "plPL" };

    std::string game_language() {
        wchar_t value[16] = {};
        DWORD size = sizeof(value);
        if (RegGetValueW(HKEY_CURRENT_USER, launch_options_key, L"LOCALE", RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS)
            return "enUS";

        std::string locale(value, value + wcslen(value));
        bool known = std::any_of(std::begin(game_languages), std::end(game_languages), [&](const char* code) { return locale == code; });
        return known ? locale : "enUS";
    }

    bool set_game_language(const std::string& locale) {
        if (std::none_of(std::begin(game_languages), std::end(game_languages), [&](const char* code) { return locale == code; }))
            return false;

        HKEY key = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, launch_options_key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return false;

        // text and speech both, as battle.net writes them when its language is changed
        std::wstring value(locale.begin(), locale.end());
        const auto bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
        bool ok = RegSetValueExW(key, L"LOCALE", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes) == ERROR_SUCCESS
            && RegSetValueExW(key, L"LOCALE_AUDIO", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes) == ERROR_SUCCESS;

        RegCloseKey(key);
        return ok;
    }

    std::optional<std::vector<std::string>> installed_game_languages() {
        const fs::path game = game_dir();
        std::ifstream file(game / ".build.info");
        if (game.empty() || !file)
            return std::nullopt;

        // a header of "Name!TYPE:size" columns split by |, then a row per build
        auto split = [](const std::string& line) {
            std::vector<std::string> parts;
            std::stringstream stream(line);
            for (std::string part; std::getline(stream, part, '|');)
                parts.push_back(part);
            return parts;
        };

        std::string line;
        if (!std::getline(file, line))
            return std::nullopt;

        const auto header = split(line);
        auto column = [&](const char* name) {
            for (size_t i = 0; i < header.size(); ++i) {
                if (header[i].rfind(name, 0) == 0 && header[i].size() > strlen(name) && header[i][strlen(name)] == '!')
                    return static_cast<int>(i);
            }
            return -1;
        };

        const int active = column("Active");
        const int tags = column("Tags");
        if (tags < 0)
            return std::nullopt;

        // the tags read like "EU? acct-SAU? geoip-US? enUS speech?:... itIT text?"
        static const std::regex text_tag(R"(([a-z]{2}[A-Z]{2}) text\?)");
        while (std::getline(file, line)) {
            const auto row = split(line);
            if (static_cast<int>(row.size()) <= tags || (active >= 0 && static_cast<int>(row.size()) > active && row[active] != "1"))
                continue;

            std::vector<std::string> languages;
            for (std::sregex_iterator it(row[tags].begin(), row[tags].end(), text_tag), end; it != end; ++it)
                languages.push_back((*it)[1].str());
            return languages;
        }

        return std::nullopt;
    }

    fs::path client_config_path() {
        fs::path dir = game_dir();
        if (dir.empty())
            dir = launcher_dir().parent_path().parent_path();
        return dir / "project-bo4.json";
    }

    std::string player_name() {
        // getJsonItem would create the file, the client makes its own on first start
        if (!fs::exists(client_config_path()))
            return "";
        return JsonUtils::getJsonItem(client_config_path(), "identity", "name");
    }

    bool set_player_name(const std::string& name) {
        return JsonUtils::replaceJsonValue(client_config_path(), name, "identity", "name");
    }

    bool read_client_config(std::vector<config_entry>& entries, std::string& error) {
        fs::path path = client_config_path();
        if (!fs::exists(path))
            JsonUtils::createDefaultJson(path);

        rapidjson::Document doc;
        if (!read_json(path, doc)) {
            error = "Invalid JSON format in project-bo4.json.";
            return false;
        }

        std::vector<std::string> current;
        flatten(doc, current, entries);
        return true;
    }

    bool write_client_config(const std::vector<config_entry>& entries, std::string& error) {
        fs::path path = client_config_path();

        rapidjson::Document doc;
        if (!read_json(path, doc)) {
            error = "Invalid JSON format in project-bo4.json.";
            return false;
        }

        // only known leaves change, arrays and anything else in the file stay as they are
        for (const auto& entry : entries) {
            rapidjson::Value* target = find_entry(doc, entry.path);
            if (!target || target->IsObject() || target->IsArray())
                continue;

            if (!set_entry(*target, entry, doc.GetAllocator())) {
                error = join_path(entry.path) + (entry.type == "int" ? " must be a whole number." : " must be a number.");
                return false;
            }
        }

        if (!write_json(path, doc)) {
            error = "Failed to save project-bo4.json.";
            return false;
        }

        return true;
    }

    void reset_client_config() {
        JsonUtils::createDefaultJson(client_config_path());
    }

    dedicated_settings read_dedicated_settings() {
        dedicated_settings values;

        rapidjson::Document doc;
        if (!read_json(client_config_path(), doc) || !doc.HasMember("dedicated") || !doc["dedicated"].IsObject())
            return values;

        const auto& section = doc["dedicated"];
        values.name = read_string(section, "name", values.name);
        values.lobby = read_string(section, "lobby", values.lobby);
        values.playlist = read_int(section, "playlist", values.playlist);
        values.rotation = read_string(section, "rotation", values.rotation);
        values.min_players = read_int(section, "min_players", values.min_players);
        values.lobby_seconds = read_int(section, "lobby_seconds", values.lobby_seconds);
        values.draw = read_string(section, "draw", values.draw);
        values.max_fps = read_int(section, "max_fps", values.max_fps);
        values.minimize = read_bool(section, "minimize", values.minimize);
        values.streaming = read_bool(section, "streaming", values.streaming);
        values.background = read_bool(section, "background", values.background);
        return values;
    }

    bool write_dedicated_settings(const dedicated_settings& values, std::string& error) {
        // the same checks the client makes, so it doesn't stay off over a bad value
        if (values.lobby != "public" && values.lobby != "custom")
            error = "The lobby must be public or custom.";
        else if (values.lobby == "custom" && values.rotation.find_first_not_of(" ,") == std::string::npos)
            error = "A custom lobby needs at least one map in its rotation.";
        else if (values.draw != "none" && values.draw != "ui" && values.draw != "all")
            error = "Draw must be none, ui or all.";
        else if (values.playlist < 0 || values.min_players < 1 || values.lobby_seconds < 0 || values.max_fps < 0)
            error = "Playlist, countdown and max FPS can't be negative, and at least 1 player is needed.";
        if (!error.empty())
            return false;

        // other sections and dedicated keys the launcher doesn't show, like xuid, stay as they are
        fs::path path = client_config_path();
        rapidjson::Document doc;
        if (fs::exists(path) && !read_json(path, doc)) {
            error = "Invalid JSON format in project-bo4.json.";
            return false;
        }
        if (!doc.IsObject())
            doc.SetObject();

        auto& allocator = doc.GetAllocator();
        if (!doc.HasMember("dedicated") || !doc["dedicated"].IsObject()) {
            doc.RemoveMember("dedicated");
            doc.AddMember("dedicated", rapidjson::Value(rapidjson::kObjectType), allocator);
        }

        auto& section = doc["dedicated"];
        write_member(section, "name", rapidjson::Value(values.name.c_str(), allocator), allocator);
        write_member(section, "lobby", rapidjson::Value(values.lobby.c_str(), allocator), allocator);
        write_member(section, "playlist", rapidjson::Value(values.playlist), allocator);
        write_member(section, "rotation", rapidjson::Value(values.rotation.c_str(), allocator), allocator);
        write_member(section, "min_players", rapidjson::Value(values.min_players), allocator);
        write_member(section, "lobby_seconds", rapidjson::Value(values.lobby_seconds), allocator);
        write_member(section, "draw", rapidjson::Value(values.draw.c_str(), allocator), allocator);
        write_member(section, "max_fps", rapidjson::Value(values.max_fps), allocator);
        write_member(section, "minimize", rapidjson::Value(values.minimize), allocator);
        write_member(section, "streaming", rapidjson::Value(values.streaming), allocator);
        write_member(section, "background", rapidjson::Value(values.background), allocator);

        if (!write_json(path, doc)) {
            error = "Failed to save project-bo4.json.";
            return false;
        }

        return true;
    }

    void remove_acts_plugin_once() {
        try {
            // done once, the marker keeps it from ever running again
            fs::path marker = launcher_dir() / "acts_plugin_removed";
            if (fs::exists(marker))
                return;

            fs::path game = game_dir();
            if (game.empty())
                return;

            bool removed = true;
            fs::path plugins = game / "project-bo4" / "plugins";
            if (fs::exists(plugins)) {
                for (const auto& entry : fs::directory_iterator(plugins)) {
                    if (_wcsicmp(entry.path().stem().c_str(), L"acts-shield-plugin") != 0)
                        continue;

                    std::error_code ec;
                    fs::remove(entry.path(), ec);
                    if (ec)
                        removed = false;
                }
            }

            // a locked plugin (game running) is tried again on the next start
            if (removed)
                std::ofstream(marker).close();
        }
        catch (const std::exception&) {
        }
    }

    std::vector<repair_step> repair_game_files() {
        std::vector<repair_step> steps;

        const fs::path game = game_dir();
        if (game.empty()) {
            steps.push_back({ "Game folder", "BlackOps4.exe was not found, put the launcher in the game folder (project-bo4/launcher).", false });
            return steps;
        }
        steps.push_back({ "Game folder", display_path(game), true });

        // #59: "Import ... not found" comes from a proxy dll an older install left in the game root
        for (const wchar_t* name : { L"d3d11.dll", L"powerprof.dll" }) {
            const fs::path path = game / name;
            const std::string file = wide_to_utf8(name);
            std::error_code error;
            if (!fs::exists(path, error)) {
                steps.push_back({ "Old " + file, "Not in the game folder, nothing to remove.", true });
                continue;
            }

            fs::remove(path, error);
            if (error)
                steps.push_back({ "Old " + file, "Could not be removed, close the game and try again: " + describe_error(error), false });
            else
                steps.push_back({ "Old " + file, "Removed. A leftover proxy dll in the game folder makes the client fail with \"Import ... not found!\".", true });
        }

        // a launch that never finished leaves this behind and the next start shows a black screen
        {
            const fs::path marker = game / "BlackOps4.start";
            std::error_code error;
            if (fs::exists(marker, error)) {
                fs::remove(marker, error);
                steps.push_back(error
                    ? repair_step{ "Leftover BlackOps4.start", "Could not be removed: " + describe_error(error), false }
                    : repair_step{ "Leftover BlackOps4.start", "Removed. A launch that did not finish leaves it behind and the game stops at a black screen.", true });
            }
            else {
                steps.push_back({ "Leftover BlackOps4.start", "Not in the game folder, nothing to remove.", true });
            }
        }

        // #51: battle.net can wipe the LPC folder, then the menus and every language's text break
        {
            const fs::path source = game / "project-bo4" / "launcher" / "LPC";
            if (!fs::exists(source)) {
                steps.push_back({ "LPC files", "The launcher's LPC folder is missing: " + display_path(source), false });
            }
            else {
                size_t files = 0;
                try {
                    for (const auto& entry : fs::recursive_directory_iterator(source, fs::directory_options::skip_permission_denied)) {
                        std::error_code error;
                        if (entry.is_regular_file(error))
                            ++files;
                    }
                }
                catch (const std::exception&) {
                }

                const auto failures = utils::syncDirectory(source, game / "LPC");
                if (failures.empty())
                    steps.push_back({ "LPC files", "Restored all " + std::to_string(files) + " LPC files in the game folder.", true });
                else
                    steps.push_back({ "LPC files", std::to_string(failures.size()) + " file(s) could not be copied: " + display_path(failures.front().path) + ", " + describe_error(failures.front().error), false });
            }
        }

        // the dll the game loads instead of the battle.net one
        {
            std::error_code error;
            const auto result = DllLoading::copyClientDll(game, error);
            steps.push_back(result == DllLoading::Result::Success
                ? repair_step{ "Client dll", "Copied XInput9_1_0.dll into the game folder.", true }
                : repair_step{ "Client dll", extraction_error(result, error), false });
        }

        // two zone files with the same name give ui errors
        {
            const fs::path support = game / "zone" / "support.ff";
            std::error_code error;
            if (!fs::exists(support, error)) {
                steps.push_back({ "Old support.ff", "Not in the game folder, nothing to remove.", true });
            }
            else {
                fs::remove(support, error);
                steps.push_back(error
                    ? repair_step{ "Old support.ff", "Could not be removed: " + describe_error(error), false }
                    : repair_step{ "Old support.ff", "Removed. Two support zone files in one folder cause ui errors.", true });
            }
        }

        // without it the client falls back to 127.0.0.1 and shows no server
        {
            const fs::path config = client_config_path();
            if (fs::exists(config)) {
                steps.push_back({ "project-bo4.json", display_path(config), true });
            }
            else {
                const std::error_code error = JsonUtils::createDefaultJson(config);
                steps.push_back(error
                    ? repair_step{ "project-bo4.json", "Could not be created: " + describe_error(error), false }
                    : repair_step{ "project-bo4.json", "Created with the default server, the file was missing.", true });
            }
        }

        return steps;
    }

    void play(play_mode mode, std::function<void(int, const char*)> progress,
        std::function<bool(const std::vector<std::string>&)> confirm_warnings, std::function<void(bool, std::string)> done) {
        bool vanilla = mode == play_mode::vanilla;
        try {
            progress(15, "Copying LPC files");

            fs::path current = launcher_dir();
            fs::path game = game_dir();
            std::vector<std::string> warnings;

            std::vector<std::string> lpc_warnings = copy_lpc_folder(game);
            if (!vanilla)
                warnings.insert(warnings.end(), lpc_warnings.begin(), lpc_warnings.end());

            progress(25, vanilla ? "Starting vanilla" : "Copying the client");

            if (!vanilla) {
                std::error_code copy_error;
                auto dll_result = DllLoading::copyClientDll(game, copy_error);
                if (dll_result != DllLoading::Result::Success) {
                    done(false, extraction_error(dll_result, copy_error));
                    return;
                }

                // delete the old support file, to avoid some getting ui errors cause of two zone files
                const fs::path support_ff = game / "zone" / "support.ff";
                std::error_code remove_error;
                fs::remove(support_ff, remove_error);
                if (remove_error)
                    warnings.push_back(file_warning("Old zone file not removed (can cause UI errors)", support_ff, remove_error));
            }

            progress(75, "Starting the game");

            // bnet's launcher for vanilla
            const char* exe_name = vanilla ? "Black Ops 4 Launcher.exe" : "BlackOps4.exe";

            fs::path exe_path;
            if (fs::exists(current / exe_name))
                exe_path = current / exe_name;
            else if (fs::exists(current.parent_path().parent_path() / exe_name))
                exe_path = current.parent_path().parent_path() / exe_name;
            else {
                done(false, std::string("Could not locate ") + exe_name + "!");
                return;
            }

            // delete our dll from the game dir, otherwise the vanilla game still loads it
            if (vanilla) {
                const fs::path dll = exe_path.parent_path() / "XInput9_1_0.dll";
                std::error_code remove_error;
                fs::remove(dll, remove_error);
                if (remove_error)
                    warnings.push_back(file_warning("Mod DLL not removed (the vanilla game may still load it)", dll, remove_error));
            }

            // the client falls back to 127.0.0.1 when this file is missing
            const fs::path config = client_config_path();
            if (!fs::exists(config)) {
                const std::error_code json_error = JsonUtils::createDefaultJson(config);
                if (json_error && !vanilla)
                    warnings.push_back(file_warning("project-bo4.json not created (the client will fall back to 127.0.0.1)", config, json_error));
            }

            for (const auto& warning : warnings)
                logger::write(logger::LOG_LEVEL_WARN, logger::LOG_LABEL_INITIALIZER, "%s", utils::replaceAll(warning, "\n", " - ").c_str());

            if (!warnings.empty() && !confirm_warnings(warnings)) {
                done(false, "Launch cancelled.");
                return;
            }

            // a dedicated server is the client started with -dedicated, it reads its setup from project-bo4.json
            bool launched = mode == play_mode::dedicated
                ? DllLoading::launchGame(exe_path, L" -dedicated")
                : DllLoading::launchGame(exe_path);

            if (!launched) {
                done(false, "Failed to start the game!");
                return;
            }

            progress(100, "Game started");
            done(true, "");
        }
        catch (const std::exception& e) {
            done(false, std::string("Failed to start the game: ") + e.what());
        }
    }
}
