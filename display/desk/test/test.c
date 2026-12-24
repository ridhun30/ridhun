// Runs the display's own logic and screens on a PC. Usage: test [payload-file]
// Writes screen-*.ppm so the real screens can be looked at.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../firmware/main/model.h"
#include "../firmware/main/ui.h"

static model_t m;
static uint16_t fb[800 * 480], buf[800 * 480];
static uint32_t ms;
static uint32_t tick(void) { return ms; }
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    uint16_t *p = (uint16_t *)px;
    for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) fb[y * 800 + x] = *p++;
    lv_display_flush_ready(d);
}
static void shot(const char *name) {
    ms += 50; lv_refr_now(NULL);
    FILE *f = fopen(name, "wb");
    fprintf(f, "P6 800 480 255\n");
    for (int i = 0; i < 800 * 480; i++) {
        uint16_t c = fb[i];
        uint8_t o[3] = {(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31};
        fwrite(o, 1, 3, f);
    }
    fclose(f);
}
static void le(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = v >> 8 * i; }
static bool word(int kind, uint32_t v, uint32_t t) { uint8_t b[5] = {kind}; le(b + 1, v); return model_message(&m, b, 5, t); }
static bool blank(uint32_t t) { uint8_t b = MSG_BLANK; return model_message(&m, &b, 1, t); }
static bool chunks(const char *s, size_t n, size_t step, uint32_t t) {
    bool ok = true;
    for (size_t i = 0; i < n; i += step) {
        uint8_t b[600] = {MSG_CHUNK};
        size_t k = n - i < step ? n - i : step;
        memcpy(b + 1, s + i, k);
        ok &= model_message(&m, b, k + 1, t);
    }
    return ok;
}
static bool send(const char *s, size_t step, uint32_t t) {
    size_t n = strlen(s);
    return word(MSG_BEGIN, n, t) && chunks(s, n, step, t) && word(MSG_COMMIT, model_crc32((const uint8_t *)s, n), t);
}
static bool holds(const char *s) {   // is this text anywhere in the model's memory?
    size_t n = strlen(s);
    for (size_t i = 0; i + n <= sizeof m; i++) if (!memcmp((char *)&m + i, s, n)) return true;
    return false;
}

#define DAY 86400LL
#define NOW (20810 * DAY + 10 * 3600 + 35 * 60)   // a Wednesday, 10:35
static char text[8192];
static void sample(void) {
    long long d = 20810 * DAY;
    snprintf(text, sizeof text,
        "desk1\nU\t%lld\nC\t25\n"
        "E\t%lld\t%lld\t-\tBudget review\nE\t%lld\t%lld\t-\tاجتماع فريق المشروع\n"
        "E\t%lld\t%lld\ta\tOffice closed\nE\t%lld\t%lld\t-\tA very long meeting name that cannot possibly fit on one line\n"
        "R\t%lld\tt\tSend expense report\nR\t%lld\tm\tRE: Supplier quote for the second phase of works\nR\t0\tm\tمراجعة العقد\n",
        (long long)NOW, d + 11 * 3600, d + 12 * 3600, d + 16 * 3600 + 1800, d + 17 * 3600, d + DAY, d + 2 * DAY,
        d + 2 * DAY + 36000, d + 2 * DAY + 39600, d - DAY, d);
}

int main(int argc, char **argv) {
    assert(model_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926);
    sample();
    model_init(&m);

    // Whole and tiny pieces both arrive intact
    assert(word(MSG_ALIVE, NOW, 1000) && send(text, 500, 1000) && m.has_data);
    assert(m.day.event_count == 4 && m.day.reminder_count == 3 && m.day.reminder_total == 25);
    assert(!strcmp(m.day.events[0].title, "Budget review") && m.day.events[2].all_day && m.day.reminders[1].is_mail);
    assert(send(text, 19, 1100) && m.day.event_count == 4);
    assert(model_now(&m, 61000) == NOW + 60);

    // Kept alive for a long time, then silence: gone at 5 seconds and not before
    for (uint32_t t = 2000; t <= 60000; t += 1000) assert(word(MSG_ALIVE, NOW, t) && m.has_data);
    model_tick(&m, 64999); assert(m.has_data && holds("Budget"));
    model_tick(&m, 65000); assert(!m.has_data && !holds("Budget") && !holds("Supplier"));
    assert(word(MSG_ALIVE, NOW, 65500) && !m.has_data);          // coming back does not revive old data
    assert(send(text, 200, 66000));
    assert(word(MSG_ALIVE, NOW, 72000) && !m.has_data);          // a late message cannot rescue it either

    // Lock: at once, nothing left behind, and also in the middle of a transfer
    assert(send(text, 200, 73000) && blank(73001) && !m.has_data && !holds("Budget"));
    assert(word(MSG_BEGIN, strlen(text), 74000) && chunks(text, 200, 100, 74000) && holds("Budget"));
    assert(blank(74001) && !holds("Budget") && !chunks(text, 100, 100, 74002));

    // Locked with a meeting soon: the time only, and the names are gone
    #define NOTICE(start, now, t) ({ uint8_t b[9] = {MSG_NOTICE}; le(b + 1, start); le(b + 5, now); model_message(&m, b, 9, t); })
    assert(send(text, 200, 75000) && holds("Budget"));
    assert(NOTICE(NOW + 300, NOW, 75100) && m.notice_start == NOW + 300 && !m.has_data && !holds("Budget"));
    assert(model_now(&m, 77100) == NOW + 2);
    model_tick(&m, 80099); assert(m.notice_start);
    model_tick(&m, 80100); assert(!m.notice_start);                              // the 5 second rule holds here too
    assert(NOTICE(NOW + 300, NOW, 81000) && blank(81001) && !m.notice_start);
    assert(NOTICE(NOW + 300, NOW, 81002) && word(MSG_ALIVE, NOW, 81003) && !m.notice_start);
    assert(NOTICE(NOW + 300, NOW, 81004) && send(text, 200, 81005) && !m.notice_start && m.has_data);
    assert(blank(81006) && !NOTICE(NOW, NOW, 81007) && !NOTICE(NOW + 9999, NOW, 81007) && !m.notice_start);

    // The millisecond counter wraps after 49 days
    assert(word(MSG_ALIVE, NOW, 0xFFFFFF00u) && send(text, 200, 0xFFFFFF00u));
    model_tick(&m, 0x100); assert(m.has_data);
    model_tick(&m, 0x1300); assert(!m.has_data);

    // Damaged or hostile input is refused
    size_t n = strlen(text);
    assert(word(MSG_BEGIN, n, 1) && chunks(text, n, 200, 1) && !word(MSG_COMMIT, 1234, 1) && !m.has_data);
    assert(word(MSG_BEGIN, n + 5, 1) && chunks(text, n, 200, 1) && !word(MSG_COMMIT, model_crc32((uint8_t *)text, n), 1));
    assert(!word(MSG_BEGIN, MAX_PAYLOAD + 1, 1) && !word(MSG_BEGIN, 0, 1) && !word(MSG_COMMIT, 0, 1) && !word(99, 0, 1));
    assert(word(MSG_BEGIN, 50, 1) && !chunks(text, 60, 60, 1) && !m.receiving);
    assert(!send("other\nE\t1\t2\t-\tx\n", 50, 1) && !m.has_data);
    static char big[MAX_PAYLOAD + 1];
    strcpy(big, "desk1\n");
    for (int i = 0; i < 40; i++) strcat(big, "E\t5\t6\t-\t"), strcat(big, i ? "x\n" : "");
    memset(big + strlen(big), 'y', 400); strcat(big, "\nE\t1\nR\nQ\t\t\t\t\t\t\n\n");
    assert(send(big, 500, 1) && m.day.event_count == MAX_EVENTS);
    srand(7);
    for (int i = 0; i < 200000; i++) {           // random messages must never crash it
        uint8_t b[64]; int k = rand() % 64;
        for (int j = 0; j < k; j++) b[j] = rand();
        if (k) b[0] %= 8;
        model_message(&m, b, k, i * 3);
        if (i % 50 == 0) {                       // and a well-formed envelope with rubbish inside
            char t[300] = "desk1\n"; int l = 6 + rand() % 290;
            for (int j = 6; j < l; j++) t[j] = "ERUCN\t\n0a-9\xD8"[rand() % 12];
            t[l] = 0; send(t, 100, i * 3);
        }
    }

    // Screens
    lv_init(); lv_tick_set_cb(tick);
    lv_display_t *disp = lv_display_create(800, 480);
    lv_display_set_flush_cb(disp, flush);
    lv_display_set_buffers(disp, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    ui_init();
    ui_show_pairing(NULL); shot("screen-pair.ppm");
    ui_show_pairing("482 915"); shot("screen-code.ppm");
    model_init(&m);
    if (argc > 1) {                              // what the PC program really sends
        FILE *f = fopen(argv[1], "rb"); assert(f);
        text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f);
        assert(send(text, 180, 1) && m.has_data);
        printf("PC payload: %d events, %d reminders of %d\n", m.day.event_count, m.day.reminder_count, m.day.reminder_total);
        ui_show_day(&m.day, m.day.updated); shot("screen-pc.ppm");
    }
    sample(); assert(send(text, 180, 1));
    ui_show_day(&m.day, NOW); shot("screen-day.ppm");
    ui_show_day(&m.day, NOW + 55 * 60); shot("screen-now.ppm");
    ui_show_day(&m.day, NOW + 9 * 3600); shot("screen-evening.ppm");
    strcpy(m.day.note, "Outlook is closed"); m.day.event_count = m.day.reminder_count = m.day.reminder_total = 0;
    ui_show_day(&m.day, NOW); shot("screen-empty.ppm");
    ui_show_notice(NOW + 25 * 60, NOW + 20 * 60 + 5); shot("screen-notice.ppm");
    // The heads-up: from 5:00 to 4:41 before the meeting, never at other times
    sample(); assert(send(text, 180, 1));
    int64_t start = m.day.events[0].start;
    int on = 0;
    for (int64_t t = start - 900; t < start + 900; t++) {
        if (t % 60 == 0 || t == start - 900) ui_show_day(&m.day, t);
        bool p = ui_pulse(t, (uint32_t)(t - start + 900) * 1000);
        assert(p == (start - t <= 300 && start - t > 280));
        on += p;
    }
    assert(on == 20);
    ui_show_day(&m.day, start - 299); ui_pulse(start - 299, 5000); shot("screen-pulse0.ppm");
    uint16_t dark = fb[150 * 800 + 5];
    ui_pulse(start - 298, 6000); shot("screen-pulse1.ppm");
    assert(fb[150 * 800 + 5] > dark);
    ui_pulse(start - 200, 7000); shot("screen-pulse2.ppm");
    assert(fb[150 * 800 + 5] == dark);
    ui_pulse(start - 299, 8000); ui_show_black(); assert(!ui_pulse(start - 299, 8100));   // locked: no pulse
    shot("screen-black.ppm");
    for (int i = 0; i < 800 * 480; i++) assert(fb[i] == 0);
    puts("all display tests passed");
}
