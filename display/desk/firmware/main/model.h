// What the display knows, and when it must go dark. Plain C with no hardware in it,
// so test/ runs exactly this code on a PC.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALIVE_TIMEOUT_MS 5000   // no word from the PC for this long: go dark and forget everything
#define MAX_PAYLOAD 6144
#define MAX_EVENTS 12
#define MAX_REMINDERS 12
#define PRAYER_DAYS 48           // the prayer table the PC leaves behind
#define MAX_PRAYERS 18
#define TITLE_BYTES 160

// First byte of every Bluetooth write
enum { MSG_ALIVE = 1, MSG_BLANK = 2, MSG_BEGIN = 3, MSG_CHUNK = 4, MSG_COMMIT = 5,
       MSG_NOTICE = 6 };   // PC locked, meeting soon: only two times, never a name

// Times are seconds since 1970 in the PC's own local time, so the display needs no time zone.
typedef struct { int64_t start, end; bool all_day; char title[TITLE_BYTES]; } event_t;
typedef struct { int64_t due; bool is_mail; char title[TITLE_BYTES]; } reminder_t;   // due 0 = no date

typedef struct { int64_t at; char kind; } prayer_t;     // f s d a m i; s = sunrise
typedef struct { int count; prayer_t items[MAX_PRAYERS]; } prayers_t;   // yesterday to tomorrow, in time order

typedef struct {
    int64_t updated;
    int event_count, reminder_count, reminder_total;
    event_t events[MAX_EVENTS];
    reminder_t reminders[MAX_REMINDERS];
    char note[TITLE_BYTES];
} day_t;

typedef struct {
    bool has_data;
    uint32_t revision;          // changes whenever the picture may have to change
    int64_t clock_base;         // PC time at clock_ms
    uint32_t clock_ms, last_heard_ms;
    day_t day;
    // Not private: survives a wipe, so the clock and prayer times go on without the PC
    int64_t table_day;          // days since 1970 of the first row
    int table_rows;
    uint16_t table[PRAYER_DAYS][6];     // minutes after midnight
    uint8_t rx[MAX_PAYLOAD + 1];
    size_t rx_len, rx_expected;
    bool receiving;
    int64_t notice_start;       // start of the coming meeting while the PC is locked, 0 = none
} model_t;

void model_init(model_t *m);
void model_wipe(model_t *m);                                            // forget everything but the clock and the prayer table
bool model_message(model_t *m, const uint8_t *p, size_t n, uint32_t now_ms);  // false = rejected
void model_tick(model_t *m, uint32_t now_ms);                           // applies the 5 second rule
bool model_prayers(const model_t *m, int64_t now, prayers_t *out);      // false = none known for today
int64_t model_now(const model_t *m, uint32_t now_ms);
uint32_t model_crc32(const uint8_t *p, size_t n);
