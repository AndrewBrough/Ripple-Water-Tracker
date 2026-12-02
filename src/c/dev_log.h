#pragma once
#include <pebble.h>

// DEV_LOG works like APP_LOG, but only in development builds
// (`WATER_DEV=1 pebble build`, which defines WATER_DEV; see wscript).
// In a normal build it compiles to nothing: no logging over Bluetooth, and
// the message text isn't even in the app.
//
// Use plain APP_LOG only for rare, genuine errors worth seeing in any build.
#ifdef WATER_DEV
#define DEV_LOG(level, ...) APP_LOG(level, __VA_ARGS__)
#else
#define DEV_LOG(level, ...) do { } while (0)
#endif
