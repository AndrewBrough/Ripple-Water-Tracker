#pragma once
// Minimal stand-in for the Pebble SDK's pebble.h, just enough to compile
// src/c/storage.c on a PC for tests/storage_test.c. Persistent storage is an
// in-memory table, and the clock is controlled by the test.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define PERSIST_DATA_MAX_LENGTH 256

typedef enum {
  APP_LOG_LEVEL_ERROR = 1,
  APP_LOG_LEVEL_WARNING = 50,
  APP_LOG_LEVEL_INFO = 100,
  APP_LOG_LEVEL_DEBUG = 200,
} AppLogLevel;

#define APP_LOG(level, ...) (fake_log_count++)
extern int fake_log_count;

// Clock: storage.c calls time(NULL); route it to a value the test sets.
extern time_t fake_now;
static inline time_t fake_time(time_t *t) {
  if (t) *t = fake_now;
  return fake_now;
}
#define time fake_time

// Persistent storage
bool persist_exists(uint32_t key);
int persist_read_data(uint32_t key, void *buffer, size_t buffer_size);
int persist_write_data(uint32_t key, const void *data, size_t size);
int32_t persist_read_int(uint32_t key);
int persist_write_int(uint32_t key, int32_t value);

// Call counters for tests
extern int fake_persist_reads;
extern int fake_persist_writes;
void fake_persist_wipe(void);
