#include "history.h"

// Civil date <-> day number conversion (Howard Hinnant's algorithm), valid
// for any Gregorian date. Avoids mktime() so time zones never shift a day.
int32_t history_date_to_days(uint32_t yyyymmdd) {
  int32_t y = (int32_t)(yyyymmdd / 10000);
  int32_t m = (int32_t)(yyyymmdd / 100 % 100);
  int32_t d = (int32_t)(yyyymmdd % 100);
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  int32_t yoe = y - era * 400;
  int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

uint32_t history_days_to_date(int32_t days) {
  days += 719468;
  int32_t era = (days >= 0 ? days : days - 146096) / 146097;
  int32_t doe = days - era * 146097;
  int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int32_t y = yoe + era * 400;
  int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int32_t mp = (5 * doy + 2) / 153;
  int32_t d = doy - (153 * mp + 2) / 5 + 1;
  int32_t m = mp + (mp < 10 ? 3 : -9);
  y += m <= 2;
  return (uint32_t)(y * 10000 + m * 100 + d);
}

int history_build_rows(const HistoryRow *records, int num_records, uint32_t today,
                       uint16_t default_goal, HistoryRow *rows, int max_rows) {
  if (max_rows <= 0) return 0;
  int32_t today_days = history_date_to_days(today);

  // How far back to go: the oldest record, capped at max_rows days.
  int32_t span = 1;
  for (int i = 0; i < num_records; i++) {
    int32_t back = today_days - history_date_to_days(records[i].date);
    if (back >= 0 && back + 1 > span) span = back + 1;
  }
  if (span > max_rows) span = max_rows;

  for (int32_t i = 0; i < span; i++) {
    rows[i] = (HistoryRow){
      .date = history_days_to_date(today_days - i),
      .count = 0,
      .goal = default_goal,
    };
  }
  for (int i = 0; i < num_records; i++) {
    int32_t back = today_days - history_date_to_days(records[i].date);
    if (back >= 0 && back < span) {
      rows[back].count = records[i].count;
      if (records[i].goal) rows[back].goal = records[i].goal;
    }
  }
  return (int)span;
}

int history_build_months(const HistoryRow *days, int num_days, HistoryMonth *months,
                         int max_months) {
  int n = 0;
  for (int i = 0; i < num_days; i++) {
    uint32_t month = days[i].date / 100;
    if (n == 0 || months[n - 1].month != month) {
      if (n == max_months) break;
      months[n++] = (HistoryMonth){ .month = month, .total = 0, .days = 0, .goal = days[i].goal };
    }
    months[n - 1].total += days[i].count;
    months[n - 1].days++;
  }
  return n;
}

int32_t history_month_average_tenths(const HistoryMonth *month) {
  if (month->days == 0) return 0;
  return (int32_t)((month->total * 10 + month->days / 2) / month->days);
}
