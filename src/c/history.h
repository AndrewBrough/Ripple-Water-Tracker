#pragma once
#include <stdbool.h>
#include <stdint.h>

// History list model. Pure C with no Pebble APIs, so it can be unit-tested
// on a PC (see tests/history_test.c).

typedef struct {
  uint32_t date;   // YYYYMMDD
  uint16_t count;
  uint16_t goal;
} HistoryRow;

// Most rows the history screen will show (about a year).
#define HISTORY_MAX_ROWS 366

// Days since 1970-01-01 for a YYYYMMDD date, and back again.
int32_t history_date_to_days(uint32_t yyyymmdd);
uint32_t history_days_to_date(int32_t days);

// Turn stored records into one row per calendar day, newest first: today at
// index 0, then every day back to the oldest record. Days with no record (the
// app wasn't opened) get count 0 and `default_goal`. Records dated after
// `today` are ignored. `records` may be in any order. Returns the row count,
// at most `max_rows`.
int history_build_rows(const HistoryRow *records, int num_records, uint32_t today,
                       uint16_t default_goal, HistoryRow *rows, int max_rows);
