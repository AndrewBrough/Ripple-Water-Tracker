#include "history_window.h"
#include "history.h"
#include "list_window.h"
#include "storage.h"
#include "dev_data.h"
#include "settings_window.h"

#define MAX_MONTHS 13  // a year of days can touch 13 calendar months

static const char *const MONTHS[] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};

static const char *prv_month_name(uint32_t month) {
  return (month >= 1 && month <= 12) ? MONTHS[month - 1] : "?";
}

// --- Shared day list -----------------------------------------------------------
// Storage is read once, when the first history screen opens. The resulting day
// list is shared by every history screen on the stack and freed when the last
// one closes, so going daily -> monthly doesn't read storage again.

static HistoryRow *s_days;
static int s_num_days;
static int s_days_users;  // history screens currently open that use s_days

// One row per calendar day, newest first, from storage (plus simulated days
// in WATER_DEV builds).
static bool prv_days_acquire(void) {
  if (s_days) {
    s_days_users++;
    return true;
  }

  storage_check_rollover();
  const DayRecord *today = storage_today();
  int num_real = storage_history_len();

  int capacity = num_real;
#ifdef WATER_DEV_DATA
  capacity += DEV_DATA_DAYS;
#endif
  DayRecord *stored = malloc(sizeof(DayRecord) * (num_real > 0 ? num_real : 1));
  HistoryRow *records = malloc(sizeof(HistoryRow) * (capacity > 0 ? capacity : 1));
  HistoryRow *days = malloc(sizeof(HistoryRow) * HISTORY_MAX_ROWS);
  if (!stored || !records || !days) {
    free(stored);
    free(records);
    free(days);
    return false;
  }

  int n = 0;
#ifdef WATER_DEV_DATA
  // Simulated days go first so any real record for the same day wins.
  n += dev_data_fill(records, DEV_DATA_DAYS, today->date);
#endif
  int num_stored = storage_read_all(stored, num_real);  // the one storage read
  for (int i = 0; i < num_stored; i++) {
    records[n++] = (HistoryRow){ .date = stored[i].date, .count = stored[i].count,
                                 .goal = stored[i].goal };
  }
  free(stored);

  s_num_days = history_build_rows(records, n, today->date, today->goal, days, HISTORY_MAX_ROWS);
  free(records);
  s_days = days;
  s_days_users = 1;
  return true;
}

static void prv_days_release(void) {
  if (s_days_users > 0 && --s_days_users == 0) {
    free(s_days);
    s_days = NULL;
    s_num_days = 0;
  }
}

// --- Screens -------------------------------------------------------------------

void history_window_push(void) {
  if (!prv_days_acquire()) return;
  ListRow *rows = malloc(sizeof(ListRow) * (s_num_days > 0 ? s_num_days : 1));
  if (!rows) {
    prv_days_release();
    return;
  }

  for (int i = 0; i < s_num_days; i++) {
    const HistoryRow *d = &s_days[i];
    ListRow *r = &rows[i];
    snprintf(r->label, sizeof(r->label), "%s %d", prv_month_name(d->date / 100 % 100),
             (int)(d->date % 100));
    snprintf(r->value, sizeof(r->value), "%u", d->count);
    r->tenths = (int32_t)d->count * 10;
    r->goal = d->goal;
  }

  list_window_push(rows, s_num_days, (ListWindowActions){
    .next = history_window_push_monthly,
    .closed = prv_days_release,
  });
}

void history_window_push_monthly(void) {
  if (!prv_days_acquire()) return;
  HistoryMonth months[MAX_MONTHS];
  int num_months = history_build_months(s_days, s_num_days, months, MAX_MONTHS);

  ListRow *rows = malloc(sizeof(ListRow) * (num_months > 0 ? num_months : 1));
  if (!rows) {
    prv_days_release();
    return;
  }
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

  list_window_push(rows, num_months, (ListWindowActions){
    .next = settings_window_push,
    .closed = prv_days_release,
  });
}
