# CodHQ Shield Launcher - inventory

What is in the fork, how the page and the launcher talk, and what the installer depends on.
Written from the real tree at `v1.1.4-cb.26` (CBServers base) plus the CodHQ changes in this branch.

## Base and remotes

| Thing | Value |
|---|---|
| Base | `CBServers/shield-launcher`, tag `v1.1.4-cb.26` (27 commits of CB patches) |
| Upstream (canonical) | `NotNierPea/shield-launcher`, `main` |
| Version macro | `source/launcher/version.hpp` -> `LAUNCHER_VERSION "1.1.4"` |
| Exe name (v1, kept on purpose) | `Shield_Launcher.exe` - `Get-ShieldLauncherPath`, `--check`/`--sync` and the content updater all use it |
| Product name | CodHQ Shield Launcher (window title, page title, resource strings) |

A GitHub fork never follows its upstream by itself, so `.github/workflows/sync-upstream.yml` does it
(weekly + manual, from `NotNierPea`, PR gated by the build).

## File map

```
source/
  launcher/
    launcher_main.cpp          window, WebView2 host, page messages, content worker, headless runs
    cli_args.cpp/.hpp          -online -offline -vanilla -name -ip -help, launch-warning dialog
    launcher_actions.cpp/.hpp  game/launcher dirs, project-bo4.json, language, dedicated, play, repair
    content_update.cpp/.hpp    manifest fetch, hashes, download, launcher swap (now disabled), --check log
    dll_loading.cpp/.hpp       XInput9_1_0.dll copy, game start, old-exe cleanup
    auto_update.cpp/.hpp       old self-updater (unused now: the installer owns binary updates)
    ui_funcs.cpp/.hpp          small Win32 helpers
    json_utils.cpp/.hpp        project-bo4.json read/write with defaults
    debugging/serverlog.cpp    launcher.log
    ui/                        the page: index.html, style.css, app.js (embedded as RCDATA)
    app.rc, resources.rc,      icon, version info, UI resources
    ui.rc, resource.h
  launcher_shortcut/           "Launch Project BO4.exe"
  utilities/                   io, nt, utils::syncDirectory, configuration
project-bo4/Latest-Release-Files/
    launcher/                  exe, dll, LPC/, images/, sounds/, packages/
    ...
tools/                         premake5, content.json, package.ps1, ship.py (release pipeline)
```

## Page <-> launcher messages

The page calls `chrome.webview.postMessage({ action, ... })`; the launcher answers through
`postWebMessageAsJson({ type, ... })`. Opening `ui/index.html` in a browser uses `previewHost` in
`app.js`, which fakes every answer.

Page -> launcher (`app.js`):

| action | fields | what the launcher does |
|---|---|---|
| `ready` | - | sends `init`, starts a content check, plays the startup sound |
| `play` | `mode`: client / vanilla | `start_play` |
| `openDedicated` | - | sends `dedicated` with the saved values |
| `launchDedicated` | `values` | writes the `dedicated` section, then plays |
| `setName` | `name` | writes `identity.name`, answers `name` |
| `openSettings` / `saveSettings` / `resetSettings` | `entries[]` | `project-bo4.json` leaves |
| `contentCheck` | `verify` | check (or full rehash), answers `content` |
| `contentDownload` / `contentCancel` | - | download everything missing / set the cancel flag |
| `repair` | - | repairs the game folder, answers `repairDone` |
| `mods` | - | lists installed mods and their state, answers `mods` |
| `modInstall` | - | file picker for a mod `.zip`; installs it, answers `mods` with `action` `installed`, `cancelled` or `failed` |
| `modToggle` | `id` | enables or disables a mod, answers `mods` |
| `modRemove` | `id` | removes a mod, answers `mods` |
| `update` | - | launcher swap (disabled in this fork, nothing happens) |
| `volume` | `value`, `save` | mci volume, saved in `launcher-config.json` |
| `closeOnPlay` | `value` | saved in `launcher-config.json` |
| `language` / `languages` | `value` | writes `LOCALE`/`LOCALE_AUDIO`, answers `languages` |
| `drag` / `resize` | `edge` | native move/size loops |
| `minimize` / `close` | - | window |
| `discord` / `docs` / `github` | - | opens Discord, the docs, our repository |

Launcher -> page: `init`, `name`, `languages`, `progress`, `window`, `playDone`, `dedicated`,
`settings`, `settingsSaved`, `content`, `contentProgress`, `contentDone`, `repairDone`, `mods`,
`update`, `error`. `mods` carries `count`, `enabled`, `error`, `action` and `items[]`
(`id`, `name`, `enabled`, `files`, `size`, `source`, `installedAt`, `error`), so a per-mod problem
shows on its row instead of failing silently. `init` carries `name`, `version`, `gameFound`, `volume`, `closeOnPlay`, `language`,
`installedLanguages` (null when `.build.info` cannot be read), `contentChecks`.

## CLI and log contract (the installer reads these)

| flag | behaviour |
|---|---|
| `--check` | content check without a window, result to `project-bo4/launcher/content-sync.log`, exit 0 when ok |
| `--check --verify` | same, rehashing every file |
| `--sync` | check, then download everything missing |
| `--repair` | fix the game folder, result to `project-bo4/launcher/repair.log`, exit 0 when every step passed |
| `--version` | prints `codhq <version>` on stdout and exits; the setup utility reads this one line |
| `--mods-list` | prints the mod list to `mods.log`, exit 0 when it could be read |
| `--mods-install <zip>` / `--mods-toggle <id>` / `--mods-remove <id>` | the same functions the page uses, result to `mods.log` |
| `--online` / `--offline` / `--vanilla` | launch and exit |
| `--name <v>` / `--ip <v>` | write `identity.name` / `demonware.ipv4` in `project-bo4.json` |
| `--help` | usage dialog |

`content-sync.log` (unchanged from upstream, `ConvertFrom-ShieldSyncLog` parses it):

```
phase <name> total <n>            (once per phase)
manifest <path or url>
ok <0|1> ready <0|1> download <n> launcher_update <0|1> error <text>
component <id> <installed|missing|outdated> download <n>
  <state> <path> download <n>
sync ok|failed <error>            (with --sync)
```

`launcher_update` is always `0` in this fork: the setup utility owns launcher updates.

`mods.log` (new):

```
mods ok|failed <error>
mod <enabled|disabled> <id> files=<n> size=<n> source=<zip>
```

`repair.log` (new):

```
step ok|failed <title> - <detail>
repair ok|failed
```

## Files the launcher reads and writes

| file | who |
|---|---|
| `project-bo4/launcher/content-url.txt` | installer writes the manifest URL (or `none`); the launcher reads it |
| `project-bo4/launcher/launcher-config.json` | volume, `closeLauncherOnPlay` |
| `project-bo4/launcher/content-sync.log`, `repair.log`, `mods.log`, `launcher.log` | written for the installer and support |
| `project-bo4/launcher/mods.json` | mod metadata: id, name, source `.zip`, install time |
| `project-bo4/mods/`, `project-bo4/mods-disabled/` | enabled and disabled mods; each is one folder, so toggling is a rename and nothing is unpacked twice |
| `project-bo4/launcher/acts_plugin_removed` | one-time marker |
| `<game>/project-bo4.json` | the client's settings: `demonware.ipv4`, `identity.name`, `dedicated.*` |
| `<game>/.build.info` | Battle.net's build info, read for the downloaded languages |
| `HKCU\Software\Blizzard Entertainment\Battle.net\Launch Options\VIPR` | `LOCALE`, `LOCALE_AUDIO` |

## Build

`tools/premake5 vs2022` (the repo's `generate.bat` uses `vs2026` for its own CI) then
`msbuild build/Shield_launcher.sln /p:Configuration=Release /p:Platform=x64`. The result is
`build/bin/x64/Release/Shield_Launcher.exe`.

The fork no longer includes `<atlbase.h>`: nothing used ATL, and the include forced the
"C++ ATL" component on anyone building from source (issue #71). VS2022 Build Tools with the C++
workload and a Windows SDK are enough.

## Branding

The CodHQ look comes from `dist/codhq-boiii` (the CodHQ BOIII page): `Segoe UI Black` wordmark,
warm black `#090807`, off-white `#f7f4f1`, one orange accent `#f97316`, "CodHQ" in white with the
game name in orange, `btn-codhq` orange-outline buttons. `ui/index.html`, `ui/style.css` and the art
in `project-bo4/Latest-Release-Files/project-bo4/launcher/images/launcher.png` carry it; the window
title, resource strings and CLI dialogs say CodHQ Shield Launcher. Both pictures are `RCDATA`
resources (`UI_ART`, `UI_ART_CLASSIC` from `images/launcher.jpg`), so the background picker in the
dock works outside a game folder too; the game's own `images/` folder is the fallback.
