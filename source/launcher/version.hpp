#pragma once

// the launcher's own version, kept equal to the client's (shield-client watermark.hpp); publish_content.py checks both
#define LAUNCHER_VERSION "1.1.4"

// Our own build's version, what the launcher reports and the setup utility compares against
// the release manifest. Tags are v<upstream>-codhq.<n>, so 1.1.4-codhq.1 is the first of ours.
#define CODHQ_VERSION "1.1.4-codhq.1"
