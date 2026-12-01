# Patch list

Everything this fork carries on top of `NotNierPea/shield-launcher`, and what is still open.
Status is "done" only when it is in the tree and was built or exercised; "deferred" says why.

## Inherited from CBServers (`v1.1.4-cb.26`)

All 27 CB commits are in by construction. The ones that matter to users:

| Patch | Files |
|---|---|
| CLI mode arguments (`-online`, `-offline`, `-vanilla`, `-name`, `-ip`) | `launcher_main/cli_args.cpp/.hpp` |
| CB default server (`demonware.ipv4` 78.157.42.107) + legacy-IP migration | `launcher_funcs/json_utils.cpp` |
| PowerShell extraction removed ("Failed to extract files!") | `launcher_funcs/dll_loading.cpp` |
| Wide paths, so non-ASCII install folders work | `utilities/io.cpp`, `launcher_funcs/*` |
| Warnings instead of silent failures for LPC / dll / `support.ff` / json | `launcher_main/launcher_actions.cpp` |
| LPC copied at the game root | `copy_lpc_folder()` |
| Default `project-bo4.json` on first CLI launch | `json_utils.cpp` |
| Upstream's self-updater disabled (ours is patch 8) | `content_update.cpp` (see ours below) |
| CI build + `tools/package.ps1` | `.github/workflows/build.yml`, `tools/package.ps1` |
| Ships the matching BO4 exe | `tools/package.ps1` |
| Launch error dialog | `cli_args.cpp`, `launcher_actions.cpp` |

## Ours

| # | Patch | Status | Where |
|---|---|---|---|
| 1 | CodHQ branding like boiii: `Segoe UI Black` wordmark, warm black, one orange accent, "CodHQ BO4", chips, GitHub/Docs/Discord links, no boiii strings, a title bar that keeps "Shield Launcher" beside the name at every window size, and a background picker that switches between our art and the classic Project BO4 picture | **Done** | `ui/index.html`, `ui/style.css`, `ui/app.js`, art `images/launcher.png` and `images/launcher.jpg` (both `RCDATA`, choice in `launcher-config.json`), window title + `fail()` in `launcher_main.cpp`, `resources.rc`, `cli_args.cpp` |
| 2 | Installer handoff with `--play online\|offline\|vanilla\|dedicated` | **Deferred** | the setup utility already plays through the launcher's own modes and `--online/--offline/--vanilla`; moving to `--play` needs a catalogue change together with the release asset (see 8) |
| 3 | Sync/verify panel: per-component rows, progress, pause, cancel, `--check`/`--sync` and `content-sync.log` byte-identical | **Done (inherited panel, verified contract)** | `content_update.cpp`, `launcher_main.cpp` (`run_headless`), files dialog in `app.js` |
| 4 | Repair: #59 leftovers, `BlackOps4.start`, LPC restore, dll re-copy, `support.ff` cleanup, each with a reason | **Done** | `repair_game_files()` in `launcher_actions.cpp`, `run_repair()` + `repair` action in `launcher_main.cpp`, Repair button in `app.js`, `--repair` |
| 5 | Language done properly: picker, installed-locale read, LPC restore, mirrors `Locales.bo4` | **Done** (picker and `.build.info` inherited, LPC restore is ours) | `launcher_actions.cpp` (`game_language`, `installed_game_languages`, repair), `app.js` |
| 6 | Mods + library: ZIP install, enable/disable, delete, per-mod errors | **Done** | `launcher_funcs/zip_archive.cpp` (new in-process reader: central directory, stored and deflate, CRC, refuses `..`, absolute paths, zip bombs and truncated archives) and `launcher_funcs/mods.cpp` (staging folder, one wrapper folder normalised, `mods.json`, enable/disable by moving between `project-bo4/mods` and `project-bo4/mods-disabled`, remove); `--mods-list/--mods-install/--mods-toggle/--mods-remove`, `mods.log`, `mods`/`modInstall`/`modToggle`/`modRemove` messages, library panel in `ui/app.js` |
| 7 | Diagnostics + polish: log viewer with copy, single instance, DPI, aria/keyboard, version reported | **Partly done** | version reported machine-readably: `--version` prints `codhq v1.1.4-codhq.8` (the tag without its leading `v` is what `install.ps1` parses to), and the same string is in `init.version` and the first line of `content-sync.log`; DPI and aria/keyboard exist upstream; the log viewer and single instance are not written yet |
| 8 | Updating: weekly upstream sync PR, the launcher's own update prompt, installer-owned binary update | **Done** | `check_launcher_update`/`install_launcher_update` in `content_update.cpp` read `launcher-manifest.json` when the page is ready and, when it names a newer build, ask **Update available — Update now / Later**; Update now downloads to `.new`, refuses a hash mismatch, swaps the running exe to `.old` and restarts (`--launcher-update` does the same without a window for testing, `launcher/launcher-url.txt` points it at a local release); upstream's self-swap stays disabled; `install.ps1` reads `launcher-manifest.json` (version, exe, SHA-256, minimum, notes) and compares it with `Shield_Launcher.exe --version`, installs through the normal Auto-update/Update path with a `.previous` backup and rollback, enforces the minimum, and keeps `download > 0` from `--check` working; `.github/workflows/sync-upstream.yml` runs `tools/sync-upstream.ps1` (merge upstream, page keep-ours, refuse native conflicts, then `tools/build-launcher.ps1` and `tools/smoke-launcher.ps1`) and opens an auto-merging `upstream-sync` PR; `.github/workflows/release.yml` builds a `v*-codhq.*` tag (refusing one that disagrees with `CODHQ_VERSION`) and attaches the exe and `launcher-manifest.json` from `tools/make-launcher-manifest.ps1`; published as `v1.1.4-codhq.1` and then `v1.1.4-codhq.2` on 2026-11-29, `v1.1.4-codhq.3` on 2026-11-30 and `v1.1.4-codhq.4` later that day (run `46500368467`, `sha256:9138f799…`), then `v1.1.4-codhq.5` and `v1.1.4-codhq.6` (the background picker, then its sizing) and `v1.1.4-codhq.7` (both pictures cover the whole window again, the chips stay on one line, and `lua.botsrandom` is a Random bot skins switch in Client settings), then `v1.1.4-codhq.8` (the launcher's own update now falls back to WinINet when WinHTTP gets no answer, gives up in seconds instead of minutes, and shows a percentage from the response's length), so `releases/latest` serves the `codhq.8` manifest |

## Deferred, with reasons

- **Client crash/progression issues** (#74, #70, #65, #64, #23, #61, #60, #56, #20): GPL-3.0 client
  internals and offsets, upstream's to fix (PR #76 open).
- **Linux/Proton**: upstream PR #3 is unmerged and large (WebKitGTK + its own zip code).
- **Content re-hosting (~2.2 GB)**: the content stays on upstream's `content` release. A mirror is
  allowed by GPL-3.0 with source, but it makes us the hosting owner.
- **CB raw server IP**: kept, moved behind a hostname with a migration list later.
- **Log viewer / single instance** (patch 7) as above.
- **Exe rename**: `Shield_Launcher.exe` stays in v1 because `Get-ShieldLauncherPath`, `--check`,
  `--sync` and the content updater all name it.

## Verification done for this branch

- `premake5 vs2022` + `msbuild Release|x64`: builds, `Shield_Launcher.exe` produced.
- Page rendered in a browser at 1000x620 (the launcher's own size) through the page's preview host:
  CodHQ wordmark, palette, chips, files dialog, Repair button.
- `--repair` on a fake game folder (dummy `BlackOps4.exe`): removed `d3d11.dll`, `BlackOps4.start`
  and `zone/support.ff`, restored 2 LPC files, copied the client dll, created `project-bo4.json`,
  wrote `repair.log` with `repair ok`.
- ZIP reader on archives made for the test: a normal mod (junk files filtered), a nested
  (`MyCoolMod/...`) mod, a stored-only mod, a deflated mod, an 8 MB single entry, a corrupt one
  (`doesn't unpack to the size the zip says`), a `..` entry (`unsafe path "../escaped.txt"`), a
  zip bomb (`unpacks to far more than it holds`) and a non-zip; every bad archive was refused with
  its reason, nothing escaped, no staging folder was left behind.
- Mods lifecycle on a fake game folder: list, install 4, disable (moved to `mods-disabled` and a
  fresh process still reports it disabled), enable, remove, and toggling a removed mod
  (`"Ghost" isn't installed any more.`).
- Library panel in the page's preview host: rows with name, files, size, source and date,
  Enable/Disable, Remove, install of a new `.zip`, summary line and toast, all over the same
  message contract the native side answers.
- Installer update path against a locally served release: installed `1.1.4-codhq.1` against a
  published `1.1.4-codhq.2` is offered, installed (version confirmed from the new exe), the old one
  kept as `.previous` and content synced afterwards; equal and older asset versions are not
  offered; below the minimum it insists and, with nothing to download, says why; a wrong SHA-256 is
  refused and leaves the old exe in place; `download > 0` from the content check alone still counts
  as an update; `Invoke-ClientAutoUpdate` installs it with the Auto-update setting on (off by
  default) - 17/17 checks.
- `install.ps1`: pure ASCII, no BOM, parses under PowerShell 5.1; full suite 285/285 under both
  shells (CI run `46309486472`) and the BO4 panel harness 59/59 after these changes.
- Launcher built from this tree with `tools/build-launcher.ps1` (MSVC 14.44, Release x64): exits 0 and
  produces `build/bin/x64/Release/Shield_Launcher.exe` and `Launch Project BO4.exe`. Run, the exe
  reports `codhq v1.1.4-codhq.2`, its version resource says `ProductName=CodHQ Shield Launcher`,
  `FileDescription=CodHQ Shield Launcher`, and `tools/smoke-launcher.ps1` passes on both.
- `tools/sync-upstream.ps1` against the real NotNierPea remote, in a throwaway clone: merged
  `upstream/main` (`a98f7f9`, `tools/master_server_ip`), kept the page, built Release x64 and passed
  the smoke test; a second run reports "Already on upstream/main". An upstream-side edit to
  `ui/index.html` that merges cleanly is still reverted to our copy; an upstream-side edit to
  `launcher_main.cpp` is refused with the file named, the merge aborted, the branch deleted and the
  checkout returned to where it started.
- The published release `v1.1.4-codhq.2` (run 46309476446) was checked with the real installer
  functions: the manifest resolves unauthenticated at `releases/latest/download` with
  `version 1.1.4-codhq.2`, `minimum 1.1.4` and
  `sha256 2f229684f1ffdbafb419cccd7c4b2efcb65c20618f2b08e8321446d6666592c2`, which equals the
  asset's hash; the exe reports `v1.1.4-codhq.2`; an up-to-date install is offered nothing; and a
  real `v1.1.4-codhq.1` launcher is offered the release and replaced through
  `Install-ShieldLauncherBinary` (`.previous` kept, hash and version verified) — 14/14.
- The first release, `v1.1.4-codhq.1` (run 46292305676), was the same shape at
  `sha256:7c84c445…`; it stays published at its own tag and its exe answers `1.1.4-codhq.1` (it
  predates `--version` carrying the tag's `v`).
- Not verified: a real Play session, WebView2 inside the built exe (the page was checked in a
  browser preview host, not inside the exe's window), and any network content sync (no BO4 or
  Battle.net on this machine).
