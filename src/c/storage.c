#include "storage.h"
#include "dev_log.h"

// Everything lives in the watch's on-device persistent storage. Nothing is
// synced to the phone or the cloud.
//
// Layout:
//   KEY_VERSION        int       schema version
//   KEY_META           Meta      ring buffer head/length
//   KEY_CHUNK_BASE+n   DayRecord[RECORDS_PER_CHUNK]
//
// The history is a ring buffer of STORAGE_HISTORY_DAYS records split into
// 256-byte chunks (the persist API's per-key limit). `head` points at today's
// (newest) record.

#define STORAGE_SCHEMA_VERSION 1
#define DEFAULT_GOAL 10

#define KEY_VERSION 1
#define KEY_META 2
#define KEY_CHUNK_BASE 100

#define RECORDS_PER_CHUNK (PERSIST_DATA_MAX_LENGTH / sizeof(DayRecord))
#define NUM_CHUNKS ((STORAGE_HISTORY_DAYS + RECORDS_PER_CHUNK - 1) / RECORDS_PER_CHUNK)

_Static_assert(sizeof(DayRecord) == 16, "DayRecord must stay 16 bytes");

typedef struct __attribute__((packed)) {
  uint16_t head;  // Ring index of today's record.
  uint16_t len;   // Number of valid records (0..STORAGE_HISTORY_DAYS).
} Meta;

static Meta s_meta;
static DayRecord s_today;

static uint32_t prv_today_date(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  return (uint32_t)((t->tm_year + 1900) * 10000 + (t->tm_mon + 1) * 100 + t->tm_mday);
}

#define CHUNK_BYTES (RECORDS_PER_CHUNK * sizeof(DayRecord))

// Read one chunk of records. `buf` must hold RECORDS_PER_CHUNK records.
static void prv_read_chunk(uint32_t chunk, DayRecord *buf) {
  memset(buf, 0, CHUNK_BYTES);
  uint32_t key = KEY_CHUNK_BASE + chunk;
  if (persist_exists(key)) {
    persist_read_data(key, buf, CHUNK_BYTES);
  }
}

static void prv_read_record(uint16_t ring_idx, DayRecord *out) {
  DayRecord buf[RECORDS_PER_CHUNK];
  prv_read_chunk(ring_idx / RECORDS_PER_CHUNK, buf);
  *out = buf[ring_idx % RECORDS_PER_CHUNK];
}

static void prv_write_record(uint16_t ring_idx, const DayRecord *rec) {
  DayRecord buf[RECORDS_PER_CHUNK];
  uint32_t chunk = ring_idx / RECORDS_PER_CHUNK;
  prv_read_chunk(chunk, buf);
  buf[ring_idx % RECORDS_PER_CHUNK] = *rec;
  int written = persist_write_data(KEY_CHUNK_BASE + chunk, buf, CHUNK_BYTES);
  if (written < 0) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "persist write failed for chunk %d: %d", (int)chunk, written);
  }
}

static void prv_write_meta(void) {
  persist_write_data(KEY_META, &s_meta, sizeof(s_meta));
}

static void prv_start_new_day(uint32_t date) {
  if (s_meta.len > 0) {
    s_meta.head = (s_meta.head + 1) % STORAGE_HISTORY_DAYS;
  }
  if (s_meta.len < STORAGE_HISTORY_DAYS) {
    s_meta.len++;
  }
  s_today = (DayRecord){
    .date = date,
    .count = 0,
    .goal = DEFAULT_GOAL,
    .first_ts = 0,
    .last_ts = 0,
  };
  prv_write_record(s_meta.head, &s_today);
  prv_write_meta();
  DEV_LOG(APP_LOG_LEVEL_INFO, "New day %lu (slot %d, %d days stored)",
          (unsigned long)date, s_meta.head, s_meta.len);
}

void storage_init(void) {
  int version = persist_exists(KEY_VERSION) ? persist_read_int(KEY_VERSION) : 0;
  if (version != STORAGE_SCHEMA_VERSION) {
    // First launch (or an incompatible layout): start clean.
    s_meta = (Meta){ .head = 0, .len = 0 };
    persist_write_int(KEY_VERSION, STORAGE_SCHEMA_VERSION);
    prv_write_meta();
  } else {
    persist_read_data(KEY_META, &s_meta, sizeof(s_meta));
  }

  if (s_meta.len > 0) {
    prv_read_record(s_meta.head, &s_today);
  }
  if (!storage_check_rollover() && s_today.goal != DEFAULT_GOAL) {
    // The goal was changed in code: apply it to today too.
    s_today.goal = DEFAULT_GOAL;
    prv_write_record(s_meta.head, &s_today);
  }
}

bool storage_check_rollover(void) {
  uint32_t date = prv_today_date();
  if (s_meta.len > 0 && s_today.date == date) {
    return false;
  }
  prv_start_new_day(date);
  return true;
}

const DayRecord *storage_today(void) {
  return &s_today;
}

void storage_add(int delta) {
  int count = (int)s_today.count + delta;
  if (count < 0) count = 0;
  if (count > UINT16_MAX) count = UINT16_MAX;
  if (count == s_today.count) return;

  uint32_t now = (uint32_t)time(NULL);
  s_today.count = (uint16_t)count;
  if (s_today.first_ts == 0 && delta > 0) {
    s_today.first_ts = now;
  }
  s_today.last_ts = now;
  prv_write_record(s_meta.head, &s_today);
}

uint16_t storage_history_len(void) {
  return s_meta.len;
}

int storage_read_all(DayRecord *out, int max) {
  int n = s_meta.len < max ? s_meta.len : max;
  if (n <= 0) return 0;
  out[0] = s_today;  // today is always current in memory

  // Walk back through the ring (newest to oldest), loading each chunk only
  // when the walk first reaches it: at most NUM_CHUNKS reads (plus one if the
  // ring wraps mid-chunk), instead of one read per day.
  DayRecord buf[RECORDS_PER_CHUNK];
  int32_t loaded = -1;
  for (int i = 1; i < n; i++) {
    uint16_t idx = (s_meta.head + STORAGE_HISTORY_DAYS - i) % STORAGE_HISTORY_DAYS;
    int32_t chunk = idx / RECORDS_PER_CHUNK;
    if (chunk != loaded) {
      prv_read_chunk((uint32_t)chunk, buf);
      loaded = chunk;
    }
    out[i] = buf[idx % RECORDS_PER_CHUNK];
  }
  return n;
}
