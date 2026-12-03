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

// Version 1 stored a glass count and a goal in glasses; version 2 stores
// millilitres. Version 1 data is converted once, at 250 mL per glass.
#define STORAGE_SCHEMA_VERSION 2
#define V1_ML_PER_GLASS 250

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
static uint16_t s_goal_ml = 2500;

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
    .amount_ml = 0,
    .goal_ml = s_goal_ml,
    .first_ts = 0,
    .last_ts = 0,
  };
  prv_write_record(s_meta.head, &s_today);
  prv_write_meta();
  DEV_LOG(APP_LOG_LEVEL_INFO, "New day %lu (slot %d, %d days stored)",
          (unsigned long)date, s_meta.head, s_meta.len);
}

static uint16_t prv_glasses_to_ml(uint16_t glasses) {
  uint32_t ml = (uint32_t)glasses * V1_ML_PER_GLASS;
  return ml > UINT16_MAX ? UINT16_MAX : (uint16_t)ml;
}

// Version 1 -> 2: same layout, but count/goal were glasses. Convert every
// stored record to mL in place, one chunk at a time.
static void prv_migrate_v1(void) {
  DayRecord buf[RECORDS_PER_CHUNK];
  for (uint32_t chunk = 0; chunk < NUM_CHUNKS; chunk++) {
    if (!persist_exists(KEY_CHUNK_BASE + chunk)) continue;
    prv_read_chunk(chunk, buf);
    for (unsigned i = 0; i < RECORDS_PER_CHUNK; i++) {
      buf[i].amount_ml = prv_glasses_to_ml(buf[i].amount_ml);
      buf[i].goal_ml = prv_glasses_to_ml(buf[i].goal_ml);
    }
    persist_write_data(KEY_CHUNK_BASE + chunk, buf, CHUNK_BYTES);
  }
  persist_write_int(KEY_VERSION, STORAGE_SCHEMA_VERSION);
  DEV_LOG(APP_LOG_LEVEL_INFO, "Converted stored history from glasses to mL");
}

void storage_init(uint16_t goal_ml) {
  s_goal_ml = goal_ml;
  int version = persist_exists(KEY_VERSION) ? persist_read_int(KEY_VERSION) : 0;
  if (version == 1) {
    prv_migrate_v1();
    version = STORAGE_SCHEMA_VERSION;
  }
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
  if (!storage_check_rollover()) {
    storage_set_goal(goal_ml);  // in case the goal changed since today began
  }
}

void storage_set_goal(uint16_t goal_ml) {
  s_goal_ml = goal_ml;
  if (s_meta.len > 0 && s_today.goal_ml != goal_ml) {
    s_today.goal_ml = goal_ml;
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

void storage_add_ml(int delta_ml) {
  int32_t ml = (int32_t)s_today.amount_ml + delta_ml;
  if (ml < 0) ml = 0;
  if (ml > UINT16_MAX) ml = UINT16_MAX;
  if (ml == s_today.amount_ml) return;

  uint32_t now = (uint32_t)time(NULL);
  s_today.amount_ml = (uint16_t)ml;
  if (s_today.first_ts == 0 && delta_ml > 0) {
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
