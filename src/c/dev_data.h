#pragma once
#include "history.h"

// Simulated history for development builds only.
//
// Everything here is compiled out unless the build defines WATER_DEV_DATA,
// which only happens when you build with `WATER_DEV=1 pebble build` (see
// wscript). A normal `pebble build` contains none of this code or data.
//
// The simulated days are only shown on the history screen; they are never
// written to the watch's storage, so real data is never mixed with fake.
#ifdef WATER_DEV_DATA

#define DEV_DATA_DAYS 60

// Fill `out` with simulated records for the DEV_DATA_DAYS days before
// `today` (today itself is left to the real data). Some days are skipped to
// show how missing days look. Returns the number of records written.
int dev_data_fill(HistoryRow *out, int max, uint32_t today);

#endif
