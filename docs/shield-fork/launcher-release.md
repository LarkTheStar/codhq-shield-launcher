# Publishing our launcher (the asset the installer updates from)

The launcher cannot update itself in this fork: `content_update.cpp` leaves its self-swap off, so
`install.ps1` owns the binary. It reads one JSON document and compares it with the version the
installed exe prints (`Shield_Launcher.exe --version` -> `codhq v<version>`, e.g.
`codhq v1.1.4-codhq.1`); the same line is the first line of `content-sync.log` from `--check`/`--sync`
and `init.version` in the page.

## The manifest

`launcher-manifest.json`, attached to the release:

```json
{
  "version": "1.1.4-codhq.1",
  "url": "https://github.com/LarkTheStar/codhq-shield-launcher/releases/download/v1.1.4-codhq.1/Shield_Launcher.exe",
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
(`Compare-ClientVersion` in `install.ps1`): `1.1.4-codhq.1` is above CB's `1.1.4-cb.26` and above
the plain `1.1.4` the setup utility installs, so a PC still running CB's launcher — and a normal
install — is offered ours as an update. A newer upstream base (`1.1.5`) always outranks ours, so
nothing is downgraded, and an equal reading is no update at all, so it cannot flap. New tags
continue the counter above CB's on the same upstream (the next one on 1.1.4 is `v1.1.4-codhq.27`),
which also keeps an older utility that compares numbers only in step; `v1.1.4-codhq.1` stays as
published.

Where the installer looks, in order:

1. `CODHQ_SHIELD_LAUNCHER_MANIFEST` (an address, or `none` to switch the check off). This is how the
   update path is exercised against a locally served release.
2. `-LauncherManifest` on the catalogue's `shield` client (`Get-GameCatalog`), defaulting to
   `https://github.com/LarkTheStar/codhq-shield-launcher/releases/latest/download/launcher-manifest.json`.

A missing manifest (404, no network) never blocks anything: the content check still runs and
`download > 0` still offers an update.

## Publishing (a tag push, nothing else)

`.github/workflows/release.yml` runs when a `v*-codhq.*` tag is pushed. It reads `CODHQ_VERSION`
from `source/launcher/version.hpp` and **fails before building** unless the tag is `v<CODHQ_VERSION>`, builds
Release x64, writes `launcher-manifest.json` with `tools/make-launcher-manifest.ps1`, and attaches it and
`Shield_Launcher.exe` to the release for that tag. It never creates a tag, so the version in this
repo has to be bumped and committed before the tag is pushed.

To publish `v1.1.4-codhq.1`:

1. Set `CODHQ_VERSION` in `source/launcher/version.hpp` to `1.1.4-codhq.1` and commit it.
2. Push the commit, then `git tag v1.1.4-codhq.1 && git push origin v1.1.4-codhq.1`.
3. Watch the **Release launcher** run create the release with both assets.

Raise the tag's `minimum` by setting the repository variable `CODHQ_LAUNCHER_MINIMUM` (Settings ->
Secrets and variables -> Actions -> Variables); it defaults to `1.1.4`. Keep it equal to the
catalogue entry's `-LauncherMinimum`, and raise both only when the setup utility really needs a
newer launcher, because a version below the minimum is installed even with Auto-update off.

## Building the asset by hand

```powershell
tools/build-launcher.ps1 -Configuration Release -Platform x64   # premake + MSBuild, then checks both exes
tools/smoke-launcher.ps1                                        # runs the exe: product name and "codhq v<version>"
tools/make-launcher-manifest.ps1 -Tag v1.1.4-codhq.1 -Repository LarkTheStar/codhq-shield-launcher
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
release tagged `v1.1.4-codhq.1`. Keep the tag, `CODHQ_VERSION` and the manifest's `version` equal -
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

`Shield_Launcher.exe` is copied to `Shield_Launcher.exe.previous`, the new file is written in its
place, and the new exe must report the published version; otherwise the previous file is put back
and the error is shown. A running launcher is never replaced: the update asks for it to be closed
first, so the two updaters cannot race.
