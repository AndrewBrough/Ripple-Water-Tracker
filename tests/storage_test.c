// Host-side tests for src/c/storage.c, using a fake pebble.h (tests/fake_pebble).
//
//   gcc -Wall -fsanitize=address,undefined -Itests/fake_pebble -Isrc/c tests/storage_test.c src/c/storage.c -o build/storage_test
//   ./build/storage_test

#include <stdlib.h>
#include "pebble.h"
#include "storage.h"

// --- Fake persistent storage -------------------------------------------------

#define FAKE_KEYS 64
static struct {
  bool used;
  uint32_t key;
  size_t size;
  uint8_t data[PERSIST_DATA_MAX_LENGTH];
} s_store[FAKE_KEYS];

int fake_log_count;
time_t fake_now;
int fake_persist_reads;
int fake_persist_writes;

void fake_persist_wipe(void) { memset(s_store, 0, sizeof(s_store)); }

static int prv_slot(uint32_t key, bool create) {
  for (int i = 0; i < FAKE_KEYS; i++) {
    if (s_store[i].used && s_store[i].key == key) return i;
  }
  if (!create) return -1;
  for (int i = 0; i < FAKE_KEYS; i++) {
    if (!s_store[i].used) {
      s_store[i].used = true;
      s_store[i].key = key;
      return i;
    }
  }
  return -1;
}

bool persist_exists(uint32_t key) { return prv_slot(key, false) >= 0; }

int persist_read_data(uint32_t key, void *buffer, size_t buffer_size) {
  fake_persist_reads++;
  int i = prv_slot(key, false);
  if (i < 0) return -1;
  size_t n = s_store[i].size < buffer_size ? s_store[i].size : buffer_size;
  memcpy(buffer, s_store[i].data, n);
  return (int)n;
}

int persist_write_data(uint32_t key, const void *data, size_t size) {
  fake_persist_writes++;
  if (size > PERSIST_DATA_MAX_LENGTH) return -1;
  int i = prv_slot(key, true);
  if (i < 0) return -1;
  memcpy(s_store[i].data, data, size);
  s_store[i].size = size;
  return (int)size;
}

int32_t persist_read_int(uint32_t key) {
  int32_t v = 0;
  persist_read_data(key, &v, sizeof(v));
  return v;
}

int persist_write_int(uint32_t key, int32_t value) {
  return persist_write_data(key, &value, sizeof(value));
}

// --- Helpers -----------------------------------------------------------------

static int s_failures;
#define EXPECT(name, actual, expected)                                          \
  do {                                                                          \
    long a_ = (long)(actual), e_ = (long)(expected);                            \
    printf("%-56s %s (got %ld, want %ld)\n", name, a_ == e_ ? "ok  " : "FAIL", a_, e_); \
    if (a_ != e_) s_failures++;                                                 \
  } while (0)

#define DAY_SECONDS (24 * 60 * 60)

static uint32_t prv_date(time_t t) {
  struct tm *tm = localtime(&t);
  return (uint32_t)((tm->tm_year + 1900) * 10000 + (tm->tm_mon + 1) * 100 + tm->tm_mday);
}

int main(void) {
  setenv("TZ", "UTC", 1);
  tzset();
  fake_now = 1764590400;  // 2025-12-01 12:00 UTC
  DayRecord recs[STORAGE_HISTORY_DAYS];

  // First launch
  fake_persist_wipe();
  storage_init(2500);
  EXPECT("first launch: 1 day stored", storage_history_len(), 1);
  EXPECT("first launch: today's date", storage_today()->date, 20251201);
  EXPECT("first launch: amount 0", storage_today()->amount_ml, 0);

  storage_add_ml(250); storage_add_ml(250); storage_add_ml(250); storage_add_ml(-250);
  EXPECT("adds and removes", storage_today()->amount_ml, 500);
  storage_add_ml(-250); storage_add_ml(-250); storage_add_ml(-250);
  EXPECT("never below zero", storage_today()->amount_ml, 0);
  storage_add_ml(250); storage_add_ml(250);
  EXPECT("amount back up", storage_today()->amount_ml, 500);

  // 200 days of use: more than the 180-day ring, so it wraps
  for (int d = 1; d < 200; d++) {
    fake_now += DAY_SECONDS;
    if (!storage_check_rollover()) { s_failures++; printf("rollover missed on day %d\n", d); }
    for (int k = 0; k < d % 13; k++) storage_add_ml(250);
  }
  EXPECT("ring holds at most 180 days", storage_history_len(), STORAGE_HISTORY_DAYS);
  EXPECT("same day: no second rollover", storage_check_rollover(), 0);

  // Reading all history touches each chunk once
  fake_persist_reads = 0;
  int n = storage_read_all(recs, STORAGE_HISTORY_DAYS);
  int reads = fake_persist_reads;
  EXPECT("read_all returns all 180 days", n, STORAGE_HISTORY_DAYS);
  printf("%-56s %s (%d reads for %d days)\n", "read_all reads each chunk once (<= 13)",
         reads <= 13 ? "ok  " : "FAIL", reads, n);
  if (reads > 13) s_failures++;

  // Contents: newest first, consecutive dates, counts as written
  int order_ok = 1, counts_ok = 1;
  for (int i = 0; i < n; i++) {
    time_t day_t = fake_now - (time_t)i * DAY_SECONDS;
    int d = 199 - i;
    if (recs[i].date != prv_date(day_t)) order_ok = 0;
    if (recs[i].amount_ml != (uint16_t)(d % 13 * 250)) counts_ok = 0;
  }
  EXPECT("read_all: newest first, one per day", order_ok, 1);
  EXPECT("read_all: amounts as written", counts_ok, 1);
  EXPECT("read_all: index 0 is today", recs[0].date, storage_today()->date);
  EXPECT("read_all: oldest kept is 179 days ago", recs[179].date,
         prv_date(fake_now - 179 * DAY_SECONDS));

  // Smaller max
  EXPECT("read_all respects max", storage_read_all(recs, 14), 14);

  // App restart: everything comes back from storage
  int today_count = storage_today()->amount_ml;
  storage_init(2500);
  EXPECT("restart: same length", storage_history_len(), STORAGE_HISTORY_DAYS);
  EXPECT("restart: today's count kept", storage_today()->amount_ml, today_count);
  n = storage_read_all(recs, STORAGE_HISTORY_DAYS);
  EXPECT("restart: day 100 back still correct", recs[100].amount_ml, (199 - 100) % 13 * 250);

  // Goal changes apply to today and to new days
  storage_set_goal(3000);
  EXPECT("set goal: today", storage_today()->goal_ml, 3000);
  fake_now += DAY_SECONDS;
  storage_check_rollover();
  EXPECT("set goal: new day", storage_today()->goal_ml, 3000);
  storage_init(2000);
  EXPECT("init with another goal updates today", storage_today()->goal_ml, 2000);
  storage_add_ml(70000);
  EXPECT("amount capped at 65535 mL", storage_today()->amount_ml, 65535);

  // Upgrading from version 1 (glass counts) converts to mL once
  fake_persist_wipe();
  persist_write_int(1, 1);  // KEY_VERSION = 1
  struct __attribute__((packed)) { uint16_t head, len; } v1_meta = { 1, 2 };
  persist_write_data(2, &v1_meta, sizeof(v1_meta));  // KEY_META
  DayRecord v1[15] = { 0 };
  v1[0] = (DayRecord){ .date = prv_date(fake_now - DAY_SECONDS), .amount_ml = 7, .goal_ml = 10 };
  v1[1] = (DayRecord){ .date = prv_date(fake_now), .amount_ml = 3, .goal_ml = 10 };
  persist_write_data(100, v1, sizeof(v1));  // KEY_CHUNK_BASE
  storage_init(2500);
  EXPECT("v1 upgrade: today's glasses now mL", storage_today()->amount_ml, 750);
  EXPECT("v1 upgrade: goal now mL", storage_today()->goal_ml, 2500);
  n = storage_read_all(recs, STORAGE_HISTORY_DAYS);
  EXPECT("v1 upgrade: both days kept", n, 2);
  EXPECT("v1 upgrade: yesterday converted", recs[1].amount_ml, 1750);
  EXPECT("v1 upgrade: yesterday's goal converted", recs[1].goal_ml, 2500);
  storage_init(2500);
  EXPECT("v1 upgrade: not converted twice", storage_today()->amount_ml, 750);

  printf("\n%s (%d failure%s)\n", s_failures ? "FAILED" : "ALL PASSED", s_failures,
         s_failures == 1 ? "" : "s");
  return s_failures ? 1 : 0;
}
