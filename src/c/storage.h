#pragma once
#include <pebble.h>

// One record per calendar day the app was used. Days you never opened the
// app have no record (treat them as 0 glasses).
//
// Packed to exactly 16 bytes so 15 records fit in one 256-byte persist value.
// If you add fields, bump STORAGE_SCHEMA_VERSION in storage.c and keep the
// struct a size that divides nicely into PERSIST_DATA_MAX_LENGTH.
typedef struct __attribute__((packed)) {
  uint32_t date;      // Local calendar date as YYYYMMDD, e.g. 20261202. The "index" of the day.
  uint16_t count;     // Glasses drunk that day.
  uint16_t goal;      // Daily goal in effect that day (for future use / stats).
  uint32_t first_ts;  // Unix time of the first glass that day (0 = none yet).
  uint32_t last_ts;   // Unix time of the most recent change that day (0 = none yet).
} DayRecord;

// Maximum number of days kept. Oldest days are overwritten after this.
#define STORAGE_HISTORY_DAYS 180

// Load state and start a new day record if the date has changed.
void storage_init(void);

// Start a fresh record if the local date is no longer today's record.
// Returns true if a new day was started.
bool storage_check_rollover(void);

// Today's record (always valid after storage_init()).
const DayRecord *storage_today(void);

// Add delta (+1 / -1) to today's count, clamped at 0, and save it.
void storage_add(int delta);

// Number of days stored (including today).
uint16_t storage_history_len(void);

// Read every stored day into `out`, newest first (index 0 is today), up to
// `max` records. Reads each storage chunk once, so this is the way to load
// history: call it once and pass the records to whatever needs them.
// Returns the number of records written.
int storage_read_all(DayRecord *out, int max);
