# Issue triage

Checked live against `NotNierPea/shield-launcher` (0 open issues, PR #3 Linux/WebKitGTK),
`CBServers/shield-launcher` (empty tracker) and `project-bo4` (18 open issues + PR #76).
"Fix" means this fork changes something; "mitigate" means the launcher detects and repairs it.

## project-bo4, open at triage time

| # | Issue | Verdict | Where |
|---|---|---|---|
| 59 | `Import -GetSystemMetrics- not found!` | **Fixed** | `repair_game_files()` removes the leftover `d3d11.dll` / `powerprof.dll` and says why; also reachable from the page (Repair) and `--repair` |
| 51 | Broken Russian, LPC wiped | **Mitigated** | repair re-copies every LPC file from `project-bo4/launcher/LPC`; the picker marks languages Battle.net has not downloaded |
| 22 | How to switch languages | **Fixed** | title-bar picker writes `LOCALE`/`LOCALE_AUDIO` and reads `.build.info` for what is installed |
| 72 | How to play offline / LAN | **Guided + preconfigured** | Offline mode in the setup utility points `demonware.ipv4` at `127.0.0.1`; the dedicated dialog writes the `dedicated` section. Server-side engine work stays upstream |
| 71, 69 | Cannot clone/build the client | **Fixed by packaging** | the installer ships the built launcher; the ATL requirement that broke plain Build Tools is gone; build steps in `inventory.md` |
| 58 | "Not an issue but a request" | Read, no code change | see notes below |
| 74, 70, 65, 64, 23, 61, 60, 56, 20 | `sv_cheats`, Lightning Strike/CTF crashes, PaP crash, camo/levelling, Shadowblade, load error | **Not ours** | client internals (GPL-3.0 offsets), tracked by upstream, PR #76 pending. Documented, not dropped |
| 75 | Project status question | Status only | answered by this plan and the docs |

Notes for #58: the request is a feature for the client, not the launcher; it is recorded here so the
sync PR keeps it visible rather than silently closing it.

## Closed upstream issues that stay closed

#77, #73, #21, #40, #42, #45, #49, #17, #24, #53, #6, #46, #35, #62, #63, #66, #67, #68, #26, #37 -
fixed upstream or `not_planned`. A fork does not reopen them; the matrix above is the record.

## NotNierPea

0 open issues, 1 open PR: #3 Linux/WebKitGTK. It is the source for mods and for Linux later; it is
not merged into this fork because it carries its own `zip_archive.cpp` (see `patch-list.md`, M5).

## CBServers

Empty tracker. Its value is the 27 patches, all of which are inherited by construction (this fork is
based on `v1.1.4-cb.26`).
