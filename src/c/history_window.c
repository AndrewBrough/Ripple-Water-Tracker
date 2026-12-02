#include "history_window.h"
#include "history.h"
#include "list_window.h"
#include "storage.h"
#include "dev_data.h"

#define MAX_MONTHS 13  // a year of days can touch 13 calendar months

static const char *const MONTHS[] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

static const char *prv_month_name(uint32_t month) {
  return (month >= 1 && month <= 12) ? MONTHS[month - 1] : "?";
}

// One row per calendar day, newest first, from storage (plus simulated days
// in WATER_DEV builds). Returns a malloc'd array the caller frees.
static HistoryRow *prv_load_days(int *num_days) {
  *num_days = 0;
  storage_check_rollover();
  const DayRecord *today = storage_today();
  int num_real = storage_history_len();

  int capacity = num_real;
#ifdef WATER_DEV_DATA
  capacity += DEV_DATA_DAYS;
#endif
  HistoryRow *records = malloc(sizeof(HistoryRow) * (capacity > 0 ? capacity : 1));
  HistoryRow *days = malloc(sizeof(HistoryRow) * HISTORY_MAX_ROWS);
  if (!records || !days) {
    free(records);
    free(days);
    return NULL;
  }

  int n = 0;
#ifdef WATER_DEV_DATA
  // Simulated days go first so any real record for the same day wins.
  n += dev_data_fill(records, DEV_DATA_DAYS, today->date);
#endif
  for (int i = 0; i < num_real; i++) {
    DayRecord rec;
    if (storage_get(i, &rec)) {
      records[n++] = (HistoryRow){ .date = rec.date, .count = rec.count, .goal = rec.goal };
    }
  }

  *num_days = history_build_rows(records, n, today->date, today->goal, days, HISTORY_MAX_ROWS);
  free(records);
  return days;
}

void history_window_push(void) {
  int num_days;
  HistoryRow *days = prv_load_days(&num_days);
  if (!days) return;
  ListRow *rows = malloc(sizeof(ListRow) * (num_days > 0 ? num_days : 1));
  if (!rows) {
    free(days);
    return;
  }

  for (int i = 0; i < num_days; i++) {
    const HistoryRow *d = &days[i];
    ListRow *r = &rows[i];
    snprintf(r->label, sizeof(r->label), "%s %d", prv_month_name(d->date / 100 % 100),
             (int)(d->date % 100));
    snprintf(r->value, sizeof(r->value), "%u", d->count);
    r->tenths = (int32_t)d->count * 10;
    r->goal = d->goal;
  }
  free(days);

  list_window_push(rows, num_days, (ListWindowActions){ .next = history_window_push_monthly });
}

void history_window_push_monthly(void) {
  int num_days;
  HistoryRow *days = prv_load_days(&num_days);
  if (!days) return;
  HistoryMonth months[MAX_MONTHS];
  int num_months = history_build_months(days, num_days, months, MAX_MONTHS);
  free(days);

  ListRow *rows = malloc(sizeof(ListRow) * (num_months > 0 ? num_months : 1));
  if (!rows) return;
  for (int i = 0; i < num_months; i++) {
    const HistoryMonth *m = &months[i];
    ListRow *r = &rows[i];
    int32_t avg = history_month_average_tenths(m);
    snprintf(r->label, sizeof(r->label), "%s %d", prv_month_name(m->month % 100),
             (int)(m->month / 100));
    if (avg > 99999) avg = 99999;  // keep "9999.9" within the 8-char value
    snprintf(r->value, sizeof(r->value), "%u.%u", (unsigned)(avg / 10 % 10000),
             (unsigned)(avg % 10));
    r->tenths = avg;
    r->goal = m->goal;
  }

  list_window_push(rows, num_months, (ListWindowActions){ .next = NULL });
}
