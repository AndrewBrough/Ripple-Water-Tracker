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
  storage_init();
  EXPECT("first launch: 1 day stored", storage_history_len(), 1);
  EXPECT("first launch: today's date", storage_today()->date, 20251201);
  EXPECT("first launch: count 0", storage_today()->count, 0);

  storage_add(+1); storage_add(+1); storage_add(+1); storage_add(-1);
  EXPECT("adds and removes", storage_today()->count, 2);
  storage_add(-1); storage_add(-1); storage_add(-1);
  EXPECT("never below zero", storage_today()->count, 0);
  storage_add(+1); storage_add(+1);
  EXPECT("count back up", storage_today()->count, 2);

  // 200 days of use: more than the 180-day ring, so it wraps
  for (int d = 1; d < 200; d++) {
    fake_now += DAY_SECONDS;
    if (!storage_check_rollover()) { s_failures++; printf("rollover missed on day %d\n", d); }
    for (int k = 0; k < d % 13; k++) storage_add(+1);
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
    if (recs[i].count != (uint16_t)(d % 13)) counts_ok = 0;
  }
  EXPECT("read_all: newest first, one per day", order_ok, 1);
  EXPECT("read_all: counts as written", counts_ok, 1);
  EXPECT("read_all: index 0 is today", recs[0].date, storage_today()->date);
  EXPECT("read_all: oldest kept is 179 days ago", recs[179].date,
         prv_date(fake_now - 179 * DAY_SECONDS));

  // Smaller max
  EXPECT("read_all respects max", storage_read_all(recs, 14), 14);

  // App restart: everything comes back from storage
  int today_count = storage_today()->count;
  storage_init();
  EXPECT("restart: same length", storage_history_len(), STORAGE_HISTORY_DAYS);
  EXPECT("restart: today's count kept", storage_today()->count, today_count);
  n = storage_read_all(recs, STORAGE_HISTORY_DAYS);
  EXPECT("restart: day 100 back still correct", recs[100].count, (199 - 100) % 13);

  printf("\n%s (%d failure%s)\n", s_failures ? "FAILED" : "ALL PASSED", s_failures,
         s_failures == 1 ? "" : "s");
  return s_failures ? 1 : 0;
}
