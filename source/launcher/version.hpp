#pragma once

// the launcher's own version, kept equal to the client's (shield-client watermark.hpp); publish_content.py checks both
#define LAUNCHER_VERSION "1.1.4"

// Our own build's version, what the launcher reports and the setup utility compares against
// the release manifest. Tags are v<upstream>-codhq.<n>, so 1.1.4-codhq.1 is the first of ours
// and 1.1.4-codhq.2 the build that first reports its tag with the leading "v".
// codhq.3 is the build with our background art inside the exe, a dock that fits the smallest
// window, one-line chips, the "Project BO4 Discord" link and the bot names the installer writes.
#define CODHQ_VERSION "1.1.4-codhq.3"
