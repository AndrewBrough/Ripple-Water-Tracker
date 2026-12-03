#include "dev_data.h"

#ifdef WATER_DEV_DATA

// Small deterministic hash so the same day always gets the same fake count.
static uint32_t prv_hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

int dev_data_fill(HistoryRow *out, int max, uint32_t today) {
  int32_t today_days = history_date_to_days(today);
  int n = 0;
  for (int i = 1; i <= DEV_DATA_DAYS && n < max; i++) {
    int32_t day = today_days - i;
    uint32_t h = prv_hash((uint32_t)day);
    if (h % 9 == 0) continue;  // ~1 in 9 days: app not opened (shows as 0)
    // Mostly 4-14, sometimes a big day, so every colour layer appears.
    // In 250 mL glasses, then to mL.
    uint16_t glasses = (h >> 8) % 7 == 0 ? 15 + (h >> 12) % 35 : 4 + (h >> 12) % 11;
    out[n++] = (HistoryRow){
      .date = history_days_to_date(day),
      .amount = glasses * 250,
      .goal = 2500,
    };
  }
  return n;
}

#endif
