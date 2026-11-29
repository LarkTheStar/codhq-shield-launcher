#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// The mods library: one folder per mod under <game>/project-bo4/mods, disabled ones under
// <game>/project-bo4/mods-disabled, so the state lives on disk and survives a restart.
// Metadata (display name, where the zip came from, when) is kept in mods.json next to the
// launcher; a mod whose metadata is gone still lists, under its folder name.
namespace mods {
    struct entry {
        std::string id;      // the folder name, what every request uses
        std::string name;    // what the page shows
        bool enabled = true;
        size_t files = 0;
        uint64_t size = 0;
        std::string source;  // the zip it was installed from, empty for a hand-made folder
        std::string installed_at;
    };

    struct result {
        bool ok = false;
        std::string error;
        std::string id;      // the mod the action was about, empty for a listing
        std::vector<entry> mods;

        result() = default;
        explicit result(bool ok, std::string error = {}) : ok(ok), error(std::move(error)) {}
    };

    std::filesystem::path mods_dir();
    std::filesystem::path disabled_dir();

    // a folder name the page and the disk both accept
    bool valid_id(const std::string& id);

    result list();

    // installs a mod zip: one wrapper folder inside the archive is taken as the mod's own
    // folder, the rest is copied under its name. A bad archive leaves nothing behind.
    result install(const std::filesystem::path& archive);

    // moves a mod between mods and mods-disabled
    result toggle(const std::string& id);

    result remove(const std::string& id);
}
