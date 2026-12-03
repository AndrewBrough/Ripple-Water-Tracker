#include "history_window.h"
#include "history.h"
#include "list_window.h"
#include "storage.h"
#include "dev_data.h"
#include "settings_window.h"
#include "settings.h"
#include "units.h"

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
    records[n++] = (HistoryRow){ .date = stored[i].date, .amount = stored[i].amount_ml,
                                 .goal = stored[i].goal_ml };
  }
  free(stored);

  s_num_days = history_build_rows(records, n, today->date, today->goal_ml, days,
                                  HISTORY_MAX_ROWS);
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

// --- Row text --------------------------------------------------------------------
// Rows keep their amount in mL, so their text can be rewritten in place when
// the screen comes back after Settings changed the unit or goal.

static void prv_format_value(ListRow *r, int decimals) {
  const UnitDef *unit = units_get(settings_unit());
  units_format(unit, (uint32_t)r->amount, decimals, false, r->value, sizeof(r->value));
  snprintf(r->unit, sizeof(r->unit), "%s", units_label_for(unit, r->value));
}

// Row 0 is today (daily) or this month (monthly): its goal follows Settings.
static void prv_refresh_daily(ListRow *rows, int num_rows) {
  const UnitDef *unit = units_get(settings_unit());
  for (int i = 0; i < num_rows; i++) prv_format_value(&rows[i], unit->decimals);
  if (num_rows > 0) rows[0].goal = storage_today()->goal_ml;
}

static void prv_refresh_monthly(ListRow *rows, int num_rows) {
  const UnitDef *unit = units_get(settings_unit());
  for (int i = 0; i < num_rows; i++) prv_format_value(&rows[i], unit->average_decimals);
  if (num_rows > 0) rows[0].goal = storage_today()->goal_ml;
}

// Under each title: the daily goal, as Settings shows it ("Medium 2.5L").
static void prv_goal_subtitle(char *buf, size_t size) {
  settings_goal_text(buf, size);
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
    r->amount = d->amount;
    r->goal = d->goal;
  }
  prv_refresh_daily(rows, s_num_days);

  list_window_push("Daily History", rows, s_num_days, (ListWindowActions){
    .next = history_window_push_monthly,
    .closed = prv_days_release,
    .refresh = prv_refresh_daily,
    .subtitle = prv_goal_subtitle,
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
    uint32_t avg = history_month_average(m);
    snprintf(r->label, sizeof(r->label), "%s %d", prv_month_name(m->month % 100),
             (int)(m->month / 100));
    r->amount = (int32_t)avg;
    r->goal = m->goal;
  }
  prv_refresh_monthly(rows, num_months);

  list_window_push("Monthly History", rows, num_months, (ListWindowActions){
    .next = settings_window_push,
    .closed = prv_days_release,
    .refresh = prv_refresh_monthly,
    .subtitle = prv_goal_subtitle,
  });
}
