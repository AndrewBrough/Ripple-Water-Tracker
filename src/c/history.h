#pragma once
#include <stdbool.h>
#include <stdint.h>

// History list model. Pure C with no Pebble APIs, so it can be unit-tested
// on a PC (see tests/history_test.c).

typedef struct {
  uint32_t date;    // YYYYMMDD
  uint16_t amount;  // the app uses mL; this code doesn't care about units
  uint16_t goal;
} HistoryRow;

// Most rows the history screen will show (about a year).
#define HISTORY_MAX_ROWS 366

// Days since 1970-01-01 for a YYYYMMDD date, and back again.
int32_t history_date_to_days(uint32_t yyyymmdd);
uint32_t history_days_to_date(int32_t days);

// Turn stored records into one row per calendar day, newest first: today at
// index 0, then every day back to the oldest record. Days with no record (the
// app wasn't opened) get amount 0 and `default_goal`. Records dated after
// `today` are ignored. `records` may be in any order. Returns the row count,
// at most `max_rows`.
int history_build_rows(const HistoryRow *records, int num_records, uint32_t today,
                       uint16_t default_goal, HistoryRow *rows, int max_rows);

// One month's summary for the monthly history screen.
typedef struct {
  uint32_t month;      // YYYYMM
  uint32_t total;      // sum of the month's day amounts
  uint16_t days;       // days counted (only days inside the history span)
  uint16_t goal;       // goal of the month's most recent day
} HistoryMonth;

// Group day rows (as produced by history_build_rows, newest first) into
// months, newest first. A month's average only counts its days that appear in
// `days`: the current month up to today, and the oldest month from its first
// recorded day. Missing days inside that span count as 0. Returns the number
// of months, at most `max_months`.
int history_build_months(const HistoryRow *days, int num_days, HistoryMonth *months,
                         int max_months);

// Average amount per day, rounded to nearest.
uint32_t history_month_average(const HistoryMonth *month);
