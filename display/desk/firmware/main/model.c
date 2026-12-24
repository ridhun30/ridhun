#include "model.h"
#include <stdlib.h>
#include <string.h>

// memset that the compiler may not drop
static void wipe(void *p, size_t n) { volatile uint8_t *b = p; while (n--) *b++ = 0; }

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

uint32_t model_crc32(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); }
    return ~c;
}

void model_init(model_t *m) { wipe(m, sizeof *m); }

void model_wipe(model_t *m) {
    wipe(&m->day, sizeof m->day);
    wipe(m->rx, sizeof m->rx);
    m->rx_len = m->rx_expected = 0;
    m->has_data = m->receiving = false;
    m->notice_start = 0;
    m->revision++;
}

// Copies at most size-1 bytes and never leaves half a UTF-8 character at the end
static void copy_text(char *to, size_t size, const char *from) {
    size_t n = strlen(from);
    if (n >= size) { n = size - 1; while (n && ((uint8_t)from[n] & 0xC0) == 0x80) n--; }
    memcpy(to, from, n);
    to[n] = 0;
}

// Splits a line at tabs, in place. Returns the number of fields.
static int split(char *line, char **f, int max) {
    int n = 0;
    while (n < max) {
        f[n++] = line;
        if (n == max || !(line = strchr(line, '\t'))) break;
        *line++ = 0;
    }
    return n;
}

static bool parse(day_t *d, char *text) {
    char *save = NULL, *line = strtok_r(text, "\n", &save);
    if (!line || strcmp(line, "desk1")) return false;
    while ((line = strtok_r(NULL, "\n", &save))) {
        char *f[5];
        int n = split(line, f, 5);
        if (!strcmp(f[0], "U") && n == 2) d->updated = strtoll(f[1], NULL, 10);
        else if (!strcmp(f[0], "C") && n == 2) d->reminder_total = atoi(f[1]);
        else if (!strcmp(f[0], "N") && n == 2) copy_text(d->note, TITLE_BYTES, f[1]);
        else if (!strcmp(f[0], "E") && n == 5 && d->event_count < MAX_EVENTS) {
            event_t *e = &d->events[d->event_count++];
            e->start = strtoll(f[1], NULL, 10);
            e->end = strtoll(f[2], NULL, 10);
            e->all_day = f[3][0] == 'a';
            copy_text(e->title, TITLE_BYTES, f[4]);
        } else if (!strcmp(f[0], "R") && n == 4 && d->reminder_count < MAX_REMINDERS) {
            reminder_t *r = &d->reminders[d->reminder_count++];
            r->due = strtoll(f[1], NULL, 10);
            r->is_mail = f[2][0] == 'm';
            copy_text(r->title, TITLE_BYTES, f[3]);
        }
    }
    if (d->reminder_total < d->reminder_count) d->reminder_total = d->reminder_count;
    return true;
}

// "pray1", the first day, then one line of six times per day
static bool parse_table(model_t *m, char *text) {
    static uint16_t t[PRAYER_DAYS][6];
    char *save = NULL, *line = strtok_r(text, "\n", &save);
    if (!line || strcmp(line, "pray1") || !(line = strtok_r(NULL, "\n", &save))) return false;
    int64_t first = strtoll(line, NULL, 10);
    int rows = 0;
    while (rows < PRAYER_DAYS && (line = strtok_r(NULL, "\n", &save))) {
        char *f[6];
        if (split(line, f, 6) != 6) return false;
        for (int i = 0; i < 6; i++) {
            int v = atoi(f[i]);
            if (v < 1 || v > 1439 || (i && v <= t[rows][i - 1])) return false;
            t[rows][i] = v;
        }
        rows++;
    }
    if (!rows || first < 1) return false;
    memcpy(m->table, t, sizeof t);
    m->table_day = first;
    m->table_rows = rows;
    return true;
}

bool model_prayers(const model_t *m, int64_t now, prayers_t *out) {
    out->count = 0;
    int64_t today = now / 86400;
    if (!now || today < m->table_day || today >= m->table_day + m->table_rows) return false;
    for (int64_t d = today - 1; d <= today + 1; d++) {
        if (d < m->table_day || d >= m->table_day + m->table_rows) continue;
        for (int i = 0; i < 6; i++)
            out->items[out->count++] = (prayer_t){d * 86400 + m->table[d - m->table_day][i] * 60, "fsdami"[i]};
    }
    return true;
}

static void drop_rx(model_t *m) {
    wipe(m->rx, sizeof m->rx);
    m->rx_len = m->rx_expected = 0;
    m->receiving = false;
}

bool model_message(model_t *m, const uint8_t *p, size_t n, uint32_t now_ms) {
    if (!n) return false;
    model_tick(m, now_ms);      // a late message must not rescue data that should be gone already
    switch (p[0]) {
    case MSG_ALIVE:
        if (n != 5) return false;
        m->clock_base = rd32(p + 1);
        m->clock_ms = now_ms;
        if (m->notice_start) { m->notice_start = 0; m->revision++; }    // unlocked again
        break;
    case MSG_NOTICE: {
        if (n != 9) return false;
        uint32_t start = rd32(p + 1), now = rd32(p + 5);
        if (start <= now || start - now > 3600) return false;
        if (m->has_data || m->receiving) model_wipe(m);
        if (m->notice_start != start) { m->notice_start = start; m->revision++; }
        m->clock_base = now;
        m->clock_ms = now_ms;
        break;
    }
    case MSG_BLANK:
        model_wipe(m);
        break;
    case MSG_BEGIN:
        drop_rx(m);
        if (n != 5 || !rd32(p + 1) || rd32(p + 1) > MAX_PAYLOAD) return false;
        m->rx_expected = rd32(p + 1);
        m->receiving = true;
        break;
    case MSG_CHUNK:
        if (!m->receiving || m->rx_len + n - 1 > m->rx_expected) { drop_rx(m); return false; }
        memcpy(m->rx + m->rx_len, p + 1, n - 1);
        m->rx_len += n - 1;
        break;
    case MSG_COMMIT: {
        bool good = m->receiving && n == 5 && m->rx_len == m->rx_expected &&
                    model_crc32(m->rx, m->rx_len) == rd32(p + 1);
        if (good) {
            m->rx[m->rx_len] = 0;
            if (m->rx[0] == 'p') good = parse_table(m, (char *)m->rx);
            else {
                wipe(&m->day, sizeof m->day);
                good = m->has_data = parse(&m->day, (char *)m->rx);
                m->notice_start = 0;
            }
            m->revision++;
        }
        drop_rx(m);
        if (!good) return false;
        break;
    }
    default:
        return false;
    }
    m->last_heard_ms = now_ms;
    return true;
}

void model_tick(model_t *m, uint32_t now_ms) {
    if ((m->has_data || m->receiving || m->notice_start) && now_ms - m->last_heard_ms >= ALIVE_TIMEOUT_MS) model_wipe(m);
    // Move the clock's base along, so the millisecond counter may wrap (every 49 days) without the PC
    while (m->clock_base && now_ms - m->clock_ms >= 3600000) { m->clock_base += 3600; m->clock_ms += 3600000; }
}

int64_t model_now(const model_t *m, uint32_t now_ms) {
    return m->clock_base ? m->clock_base + (uint32_t)(now_ms - m->clock_ms) / 1000 : 0;
}
