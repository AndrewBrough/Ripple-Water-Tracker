// Host-side unit tests for src/c/history.c (no Pebble SDK needed).
//
//   gcc -Wall -Isrc/c tests/history_test.c src/c/history.c -o build/history_test && ./build/history_test

#include <stdio.h>
#include "history.h"

static int s_failures;
#define EXPECT(name, actual, expected)                                          \
  do {                                                                          \
    long a_ = (long)(actual), e_ = (long)(expected);                            \
    printf("%-52s %s (got %ld, want %ld)\n", name, a_ == e_ ? "ok  " : "FAIL", a_, e_); \
    if (a_ != e_) s_failures++;                                                 \
  } while (0)

int main(void) {
  // Date conversion
  EXPECT("1970-01-01 is day 0", history_date_to_days(19700101), 0);
  EXPECT("2026-12-02 round trip", history_days_to_date(history_date_to_days(20261202)), 20261202);
  EXPECT("day after 2028-02-28 is 02-29 (leap)",
         history_days_to_date(history_date_to_days(20280228) + 1), 20280229);
  EXPECT("day after 2027-02-28 is 03-01",
         history_days_to_date(history_date_to_days(20270228) + 1), 20270301);
  EXPECT("day before 2027-01-01 is 2026-12-31",
         history_days_to_date(history_date_to_days(20270101) - 1), 20261231);

  HistoryRow rows[HISTORY_MAX_ROWS];

  // Only today
  HistoryRow one[] = { { 20261202, 4, 10 } };
  int n = history_build_rows(one, 1, 20261202, 10, rows, HISTORY_MAX_ROWS);
  EXPECT("only today: 1 row", n, 1);
  EXPECT("only today: count", rows[0].count, 4);

  // No records at all still shows today
  n = history_build_rows(NULL, 0, 20261202, 10, rows, HISTORY_MAX_ROWS);
  EXPECT("no records: today row", n, 1);
  EXPECT("no records: today is 0", rows[0].count, 0);

  // Gaps get filled with zero rows, newest first, across a month boundary
  HistoryRow gaps[] = {
    { 20261128, 12, 10 },  // out of order on purpose
    { 20261202, 3, 10 },
    { 20261130, 7, 10 },
  };
  n = history_build_rows(gaps, 3, 20261202, 10, rows, HISTORY_MAX_ROWS);
  EXPECT("gaps: 5 days from 11-28 to 12-02", n, 5);
  EXPECT("gaps: row 0 is today", rows[0].date, 20261202);
  EXPECT("gaps: row 0 count", rows[0].count, 3);
  EXPECT("gaps: row 1 is 12-01", rows[1].date, 20261201);
  EXPECT("gaps: row 1 missing day is 0", rows[1].count, 0);
  EXPECT("gaps: row 2 is 11-30", rows[2].date, 20261130);
  EXPECT("gaps: row 2 count", rows[2].count, 7);
  EXPECT("gaps: row 4 is 11-28", rows[4].date, 20261128);
  EXPECT("gaps: row 4 count", rows[4].count, 12);

  // Records from the future (clock changed) are ignored
  HistoryRow future[] = { { 20261210, 9, 10 }, { 20261201, 2, 10 } };
  n = history_build_rows(future, 2, 20261202, 10, rows, HISTORY_MAX_ROWS);
  EXPECT("future record ignored: 2 rows", n, 2);
  EXPECT("future record ignored: today is 0", rows[0].count, 0);

  // Very old records are capped
  HistoryRow old[] = { { 20240101, 5, 10 } };
  n = history_build_rows(old, 1, 20261202, 10, rows, 30);
  EXPECT("old record: capped at max rows", n, 30);

  // Monthly averages
  HistoryRow month_records[] = {
    { 20261202, 6, 10 },   // Dec: 6 + 0 (Dec 1 missing) -> 3.0
    { 20261130, 10, 10 },  // Nov 28-30: 9 + 0 + 10 -> 19 / 3 = 6.3
    { 20261128, 9, 10 },
  };
  n = history_build_rows(month_records, 3, 20261202, 10, rows, HISTORY_MAX_ROWS);
  HistoryMonth months[16];
  int m = history_build_months(rows, n, months, 16);
  EXPECT("months: 2 months", m, 2);
  EXPECT("months: newest first", months[0].month, 202612);
  EXPECT("months: Dec counts only days up to today", months[0].days, 2);
  EXPECT("months: Dec average 3.0", history_month_average_tenths(&months[0]), 30);
  EXPECT("months: Nov from first record only", months[1].days, 3);
  EXPECT("months: Nov average 6.3 (rounded)", history_month_average_tenths(&months[1]), 63);

  HistoryRow one_day[] = { { 20261202, 7, 10 } };
  n = history_build_rows(one_day, 1, 20261202, 10, rows, HISTORY_MAX_ROWS);
  m = history_build_months(rows, n, months, 16);
  EXPECT("months: single day gives one month", m, 1);
  EXPECT("months: single day average 7.0", history_month_average_tenths(&months[0]), 70);

  HistoryRow year_span[] = { { 20260115, 4, 10 } };
  n = history_build_rows(year_span, 1, 20261202, 10, rows, HISTORY_MAX_ROWS);
  m = history_build_months(rows, n, months, 16);
  EXPECT("months: Jan 15 to Dec 2 is 12 months", m, 12);
  EXPECT("months: oldest is Jan 2026", months[11].month, 202601);
  EXPECT("months: max months respected", history_build_months(rows, n, months, 5), 5);

  printf("\n%s (%d failure%s)\n", s_failures ? "FAILED" : "ALL PASSED", s_failures,
         s_failures == 1 ? "" : "s");
  return s_failures ? 1 : 0;
}
