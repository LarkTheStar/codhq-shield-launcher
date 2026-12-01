#pragma once

// the launcher's own version, kept equal to the client's (shield-client watermark.hpp); publish_content.py checks both
#define LAUNCHER_VERSION "1.1.4"

// Our own build's version, what the launcher reports and the setup utility compares against
// the release manifest. Tags are v<upstream>-codhq.<n>, so 1.1.4-codhq.1 is the first of ours
// and 1.1.4-codhq.2 the build that first reports its tag with the leading "v".
// codhq.3 is the build with our background art inside the exe, a dock that fits the smallest
// window, one-line chips, the "Project BO4 Discord" link and the bot names the installer writes.
// codhq.4 adds the launcher's own update prompt: it reads launcher-manifest.json when it opens and
// offers Update now / Later, installing the exe itself after checking its SHA-256; the title bar
// also keeps its "Shield Launcher" subtitle at every window size.
// codhq.5 adds the background picker: our own art or the classic Project BO4 picture, both built
// into the exe and remembered in launcher-config.json. codhq.6 sizes the classic picture to the
// window's height instead of covering it, which over-zoomed it in a maximized window.
// codhq.7 covers the window again (the height fit left a bare band beside the classic picture in a
// window wider than 700x600) and turns lua.botsrandom into a Random bot skins switch in Client
// settings, so the client's random bots setting can only be written as the 1 or 0 it reads.
// codhq.8 hardens the launcher's own update: a machine whose WinHTTP is filtered used to sit at
// "Downloading..." until every attempt timed out, so the release check now gives up in seconds, the
// download falls back to WinINet (a different stack, the browser's) when WinHTTP gets no answer, and
// the prompt shows a percentage from the response's own length instead of a silent label.
#define CODHQ_VERSION "1.1.4-codhq.8"
