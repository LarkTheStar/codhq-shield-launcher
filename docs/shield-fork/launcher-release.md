# Publishing our launcher (the asset the installer updates from)

Two readers use one JSON document. The launcher itself reads it when it opens and asks **Update
available — Update now / Later** when it names a newer build (since `1.1.4-codhq.4`); `install.ps1`
reads the same document for a fresh install and for the setup utility's Update. Both compare it with
the version the installed exe prints (`Shield_Launcher.exe --version` -> `codhq v<version>`, e.g.
`codhq v1.1.4-codhq.8`); the same line is the first line of `content-sync.log` from `--check`/`--sync`
and `init.version` in the page. They never race on the exe: the launcher asks before a game starts
and the utility runs while the launcher is closed.

## The manifest

`launcher-manifest.json`, attached to the release:

```json
{
  "version": "1.1.4-codhq.8",
  "url": "https://github.com/LarkTheStar/codhq-shield-launcher/releases/download/v1.1.4-codhq.8/Shield_Launcher.exe",
  "sha256": "<64 lowercase hex characters>",
  "minimum": "1.1.4"
}
```

| field | use |
|---|---|
| `version` | compared with the installed exe; a higher one is an update, an equal or lower one is not |
| `url` | the exe to download; `http(s)` only |
| `sha256` | required whenever `url` is present; a mismatch is refused and nothing is replaced |
| `minimum` | the oldest build this setup utility accepts; below it the utility insists on the update |
| `notes` | optional; the update prompt does not show it yet, and any other field is ignored |

Versions compare by upstream base first, then by whose build it is, then by the counter
(`Compare-ClientVersion` in `install.ps1`): `1.1.4-codhq.2` is above CB's `1.1.4-cb.26` and above
the plain `1.1.4` the setup utility installs, so a PC still running CB's launcher — and a normal
install — is offered ours as an update. A newer upstream base (`1.1.5`) always outranks ours, so
nothing is downgraded, and an equal reading is no update at all, so it cannot flap. New tags
continue our own counter on the same upstream (`v1.1.4-codhq.2` after `v1.1.4-codhq.1`); both stay
published, and each release remains downloadable at its own tag.

Where the installer looks, in order:

1. `CODHQ_SHIELD_LAUNCHER_MANIFEST` (an address, or `none` to switch the check off). This is how the
   update path is exercised against a locally served release.
2. `-LauncherManifest` on the catalogue's `shield` client (`Get-GameCatalog`), defaulting to
   `https://github.com/LarkTheStar/codhq-shield-launcher/releases/latest/download/launcher-manifest.json`.

A missing manifest (404, no network) never blocks anything: the content check still runs and
`download > 0` still offers an update.

## The launcher's own prompt

`content::check_launcher_update()` runs once when the page is ready — beside the content check and
also with content checks off — and `install_launcher_update()` does the swap:

- it offers the update when `compare_versions(version, CODHQ_VERSION) > 0`; an older or equal
  version, a missing manifest, an unreachable server or a manifest without `url`/`sha256` is only a
  debug log line, and nothing is offered or installed;
- the manifest fetch and the exe download try WinHTTP first and, when WinHTTP gets no answer at all,
  fetch the same address through WinINet (`wininet.dll`, the browser's stack); the release check gives
  up in seconds (5/5/5/12 s, two attempts, against the content download's four) instead of sitting at
  "Downloading…", the prompt shows a percentage from the response's `Content-Length`, and
  `CODHQ_LAUNCHER_NO_WINHTTP=1` forces the fallback where WinHTTP already works;
- `Update now` downloads the exe to `Shield_Launcher.exe.new`, refuses it unless its SHA-256 matches
  the manifest, renames the running exe to `Shield_Launcher.exe.old`, moves the new one in and
  restarts itself (`--updated`); the next start deletes `.old`;
- `Later` closes the dialog; the next launch asks again. Nothing is remembered as declined, because
  a build that stops prompting is a build nobody updates;
- `launcher/launcher-url.txt` overrides the manifest address the way `content-url.txt` does for the
  game files: a URL, a local folder holding `launcher-manifest.json`, or `none` for no check. That
  is how the prompt is exercised against a release that is not published yet;
- `Shield_Launcher.exe --launcher-update` runs the same check and swap without a window and writes
  `launcher/launcher-update.log` (`launcher_release <version> available <0|1>`, `downloaded <n>` per
  MiB, then `swap ok <version>` or `swap failed <error>`); it is the updater's test path, next to
  `--check`/`--sync`/`--repair`. Those two never swap: they print a `launcher_release ...` line so the
  setup utility can see the answer, and its own update path decides for an install.

## Publishing (a tag push, nothing else)

`.github/workflows/release.yml` runs when a `v*-codhq.*` tag is pushed. It reads `CODHQ_VERSION`
from `source/launcher/version.hpp` and **fails before building** unless the tag is `v<CODHQ_VERSION>`, builds
Release x64, writes `launcher-manifest.json` with `tools/make-launcher-manifest.ps1`, and attaches it and
`Shield_Launcher.exe` to the release for that tag. It never creates a tag, so the version in this
repo has to be bumped and committed before the tag is pushed.

`v1.1.4-codhq.8` is the latest published release (2026-12-01, run `46668813765`,
`sha256:42561da0…`, exe 1,669,632 bytes). It hardens the launcher's own update so a machine whose
WinHTTP is filtered is not left at "Downloading…": the fallback and the shorter session above are
what a .7 user's copy needs in order to reach this release at all. `v1.1.4-codhq.7` covers the
window with both pictures again, because
`.6`'s height fit left a bare band beside the classic 700x600 picture in a window wider than it,
keeps the chips on one line and the dock inside the 1000x620 minimum window, and renders
`lua.botsrandom` in Client settings as a **Random bot skins** switch that writes only the 1 or 0
the client reads. `.5` added the background picker in the dock, which switches between our own art
and the classic Project BO4 picture (both built into the exe, the choice kept in
`launcher-config.json` under `launcher.background` as `operator` or `classic`).
`.4` added the launcher's own update prompt, the
`--launcher-update` test path and the title bar that keeps "Shield Launcher" at every window size.
To publish the next one:

1. Set `CODHQ_VERSION` in `source/launcher/version.hpp` to the new `1.1.4-codhq.<n>` and commit it.
2. Push the commit, then `git tag v1.1.4-codhq.<n> && git push origin v1.1.4-codhq.<n>`.
3. Watch the **Release launcher** run create the release with both assets.

Raise the tag's `minimum` by setting the repository variable `CODHQ_LAUNCHER_MINIMUM` (Settings ->
Secrets and variables -> Actions -> Variables); it defaults to `1.1.4`. Keep it equal to the
catalogue entry's `-LauncherMinimum`, and raise both only when the setup utility really needs a
newer launcher, because a version below the minimum is installed even with Auto-update off.

## Building the asset by hand

```powershell
tools/build-launcher.ps1 -Configuration Release -Platform x64   # premake + MSBuild, then checks both exes
tools/smoke-launcher.ps1                                        # runs the exe: product name and "codhq v<version>"
tools/make-launcher-manifest.ps1 -Tag v1.1.4-codhq.8 -Repository LarkTheStar/codhq-shield-launcher
```

`build-launcher.ps1` picks the premake action from the installed MSVC: VS 2026's v145 tools get
`vs2026` (which also writes `build/Shield_launcher.slnx`), anything older gets `vs2022`. Forcing
`vs2026` on a machine with only v143 fails with `MSB8020: The build tools for v145 ... cannot be found`.

That writes `launcher-manifest.json` (gitignored) beside the checkout's exe.

A Release build also copies both exes into the tracked tree the installer's package step ships
(`project-bo4/Latest-Release-Files/project-bo4/launcher/Shield_Launcher.exe` and
`project-bo4/Latest-Release-Files/Launch Project BO4.exe`). **Those copies are the fork's intended
build output and are meant to be committed with the build**, so `git status` shows them modified
after every Release build. `tools/smoke-launcher.ps1` fails when a tracked copy is not byte-identical
to `build/bin/x64/Release/`, so a stale one cannot be committed unnoticed. Attach both files to the
release tagged `v1.1.4-codhq.8`. Keep the tag, `CODHQ_VERSION` and the manifest's `version` equal -
the installer compares the exe's report with the manifest, so their drifting apart shows up as a
repeated update prompt.

## Syncing with upstream (NotNierPea)

`.github/workflows/sync-upstream.yml` runs weekly (Mondays 05:00 UTC) and on demand. It calls
`tools/sync-upstream.ps1`, which:

1. adds/fetches the `upstream` remote (`https://github.com/NotNierPea/shield-launcher.git`) and stops
   when `upstream/main` is already contained;
2. creates `sync/upstream-<yyyyMMdd>` and merges `upstream/main` into it;
3. keeps this fork's page on any upstream change to `source/launcher/ui/index.html`, `style.css` or
   `app.js` -- a textual conflict is resolved with our side and a clean auto-merge of those files is
   reverted to our side (upstream's new text is then ported by hand);
4. refuses anything else that conflicts, listing the files and deleting the branch, so a native
   upstream change is reviewed instead of dropped;
5. builds Release x64 with `tools/build-launcher.ps1` and runs `tools/smoke-launcher.ps1`.

The workflow then pushes the branch, creates or updates the `upstream-sync` label, opens the PR and
enables auto-merge (`gh pr merge --auto --squash`), so it lands only when the branch's checks are
green. Running the script by hand does the same merge, build and smoke test on the sync branch.

## What an update does

From the launcher's own prompt: the new exe waits as `Shield_Launcher.exe.new` until its SHA-256
matches, then the running exe becomes `Shield_Launcher.exe.old` and the new one takes its place; a
failed move puts the old file back and the dialog shows the error. The launcher then restarts itself.

From the setup utility: `Shield_Launcher.exe` is copied to `Shield_Launcher.exe.previous`, the new
file is written in its place, and the new exe must report the published version; otherwise the
previous file is put back and the error is shown. It runs with the launcher closed, so the two
updaters cannot race.
