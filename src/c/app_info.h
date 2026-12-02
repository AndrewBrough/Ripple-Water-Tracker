#pragma once

// App name and build version, shown at the bottom of the Settings screen.
#define APP_NAME "Ripple Water Tracker"

// Short git commit hash the app was built from, passed in by wscript, e.g.
// "83598af", or "83598af-dirty" if there were uncommitted changes.
#ifndef APP_COMMIT
#define APP_COMMIT "unknown"
#endif
