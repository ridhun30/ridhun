// Runs the display's own logic and screens on a PC. Usage: test [payload-file]
// Writes screen-*.ppm so the real screens can be looked at.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../firmware/main/model.h"
#include "../firmware/main/ui.h"

static model_t m;
static prayers_t pr;
static const char *TABLE = "pray1\n20809\n310\t394\t712\t893\t1028\t1118\n310\t394\t712\t893\t1029\t1119\n311\t395\t713\t894\t1030\t1120\n";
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
// A finger, and time passing with the display's own loop
static lv_point_t finger;
static bool touching;
static void read_finger(lv_indev_t *i, lv_indev_data_t *d) {
    (void)i;
    d->point = finger;
    d->state = touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static void run(int for_ms) { for (int i = 0; i < for_ms; i += 10) { ms += 10; lv_timer_handler(); ui_touch(); } }
static void press(int x, int y0, int y1) {
    touching = true;
    for (int i = 0; i <= 10; i++) { finger.x = x; finger.y = y0 + (y1 - y0) * i / 10; run(40); }
    run(200);                    // held still, so it does not fly on
}
static void swipe(int x, int y0, int y1) { press(x, y0, y1); touching = false; run(1500); }
static void flick(int x0, int x1, int y) {               // a quick sideways swipe
    touching = true;
    for (int i = 0; i <= 6; i++) { finger.x = x0 + (x1 - x0) * i / 6; finger.y = y; run(20); }
    touching = false; run(600); lv_refr_now(NULL);
}
#define RIGHT(y) flick(250, 550, y)
#define LEFT(y) flick(550, 250, y)
static uint32_t area(int x0, int x1, int y0, int y1) {   // a fingerprint of part of the screen
    uint32_t h = 2166136261u;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) h = (h ^ fb[y * 800 + x]) * 16777619u;
    return h;
}
static bool drawn(int x0, int x1, int y0, int y1) {       // is any text there?
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) if ((fb[y * 800 + x] >> 5 & 63) > 32) return true;
    return false;
}
#define ROW3(x) drawn(x, x + 330, 355, 420)
#define TOP area(0, 800, 0, 205)
#define EVENTS area(0, 392, 210, 423)
#define TASKS area(401, 800, 210, 423)
#define MORE area(540, 780, 435, 480)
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

static void day_at(int64_t t) { model_prayers(&m, t, &pr); ui_show_day(&m.day, &pr, t); }
static void idle_at(int64_t t, int64_t notice) { model_prayers(&m, t, &pr); ui_show_idle(&pr, t, notice); }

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

    // Prayer times and the clock go on through a lock and without the PC; the names do not
    assert(send(TABLE, 50, 90000) && word(MSG_ALIVE, NOW, 90000) && send(text, 200, 90000) && m.has_data);
    assert(blank(90001) && !holds("Budget") && model_prayers(&m, NOW, &pr) && pr.count == 18 && model_now(&m, 100000) == NOW + 10);
    assert(send(text, 200, 91000)); model_tick(&m, 96000);
    assert(!m.has_data && !holds("Budget") && model_prayers(&m, NOW, &pr));
    assert(pr.items[7].at == 20810 * DAY + 394 * 60 && pr.items[7].kind == 's');
    assert(model_prayers(&m, NOW + DAY, &pr) && pr.count == 12 && !model_prayers(&m, NOW + 2 * DAY, &pr) && !model_prayers(&m, 0, &pr));
    assert(!send("pray1\n20809\n310\t394\n", 50, 97000) && !send("pray1\n20809\n9\t8\t7\t6\t5\t4\n", 50, 97000));
    assert(model_prayers(&m, NOW, &pr) && !m.has_data);                         // a bad table changes nothing
    uint32_t w = 90000;                                                         // 60 days alone, past the counter's wrap
    for (int k = 0; k < 60 * 24 * 4; k++) { w += 900000; model_tick(&m, w); }
    assert(model_now(&m, w) == NOW + 60 * DAY);
    model_init(&m); assert(!model_prayers(&m, model_now(&m, 5), &pr));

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
            for (int j = 6; j < l; j++) t[j] = "ERUCNr\t\n0a-9\xD8"[rand() % 13];
            t[l] = 0; send(t, 100, i * 3);
        }
    }

    // Screens
    model_init(&m); assert(send(TABLE, 100, 1));
    lv_init(); lv_tick_set_cb(tick);
    lv_display_t *disp = lv_display_create(800, 480);
    lv_display_set_flush_cb(disp, flush);
    lv_display_set_buffers(disp, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    ui_init();
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, read_finger);
    ui_show_pairing(NULL); shot("screen-pair.ppm");
    ui_show_pairing("482 915"); shot("screen-code.ppm");
    if (argc > 1) {                              // what the PC program really sends
        FILE *f = fopen(argv[1], "rb"); assert(f);
        text[fread(text, 1, sizeof text - 1, f)] = 0; fclose(f);
        assert(send(text, 180, 1) && m.has_data);
        printf("PC payload: %d events, %d reminders of %d\n", m.day.event_count, m.day.reminder_count, m.day.reminder_total);
        day_at(m.day.updated); shot("screen-pc.ppm");
    }
    sample(); assert(send(text, 180, 1));
    day_at(NOW); shot("screen-day.ppm");
    day_at(NOW + 55 * 60); shot("screen-now.ppm");
    day_at(NOW + 9 * 3600); shot("screen-evening.ppm");
    long long mid = 20810 * DAY;
    static const int AT[] = {60, 5 * 60 + 30, 12 * 60, 15 * 60, 17 * 60 + 9, 23 * 60};
    for (int i = 0; i < 6; i++) { char n[32]; day_at(mid + AT[i] * 60); snprintf(n, sizeof n, "screen-p%d.ppm", i); shot(n); }
    // The last 15 minutes of Asr (it ends at 17:09): pulses at 15:00 and 5:00 left, and at no other time
    m.day.event_count = 0;
    int64_t end = mid + (17 * 60 + 9) * 60; int beats = 0;
    for (int64_t t = end - 3600; t < end; t++) {
        if (t % 60 == 0) day_at(t);
        int64_t l = end - t;
        bool p = ui_pulse(t, (uint32_t)(t - end + 3600) * 1000);
        assert(p == ((l <= 900 && l > 880) || (l <= 300 && l > 280)));
        beats += p;
    }
    assert(beats == 40);
    day_at(end - 895); ui_pulse(end - 895, 0); shot("screen-e0.ppm");
    ui_pulse(end - 894, 1000); shot("screen-e1.ppm");
    ui_pulse(end - 800, 2000);
    strcpy(m.day.note, "Outlook is closed"); m.day.event_count = m.day.reminder_count = m.day.reminder_total = 0;
    day_at(NOW); shot("screen-empty.ppm");
    idle_at(NOW, 0); shot("screen-idle.ppm");
    idle_at(NOW + 5 * 3600, 0); shot("screen-idle2.ppm");
    idle_at(NOW + 20 * 60 + 5, NOW + 25 * 60); shot("screen-idle3.ppm");
    ui_show_notice(NOW + 25 * 60, NOW + 20 * 60 + 5); shot("screen-notice.ppm");
    // The heads-up: from 5:00 to 4:41 before the meeting, never at other times
    sample(); assert(send(text, 180, 1));
    int rows = m.table_rows; m.table_rows = 0;   // meetings only
    int64_t start = m.day.events[0].start;
    int on = 0;
    for (int64_t t = start - 900; t < start + 900; t++) {
        if (t % 60 == 0 || t == start - 900) day_at(t);
        bool p = ui_pulse(t, (uint32_t)(t - start + 900) * 1000);
        assert(p == (start - t <= 300 && start - t > 280));
        on += p;
    }
    assert(on == 20);
    m.table_rows = rows;
    day_at(start - 299); ui_pulse(start - 299, 5000); shot("screen-pulse0.ppm");
    uint16_t dark = fb[150 * 800 + 5];
    ui_pulse(start - 298, 6000); shot("screen-pulse1.ppm");
    assert(fb[150 * 800 + 5] > dark);
    ui_pulse(start - 200, 7000); shot("screen-pulse2.ppm");
    assert(fb[150 * 800 + 5] == dark);
    // Two lists, each moved by its own side only, stopping on whole rows
    static char full[8192] = "";
    int at = snprintf(full, sizeof full, "desk1\nU\t%lld\nC\t15\n", (long long)NOW);
    for (int i = 0; i < 12; i++) at += snprintf(full + at, sizeof full - at, "E\t%lld\t%lld\t-\tEvent %d\n",
        (long long)NOW + 3600 * (i + 1), (long long)NOW + 3600 * (i + 1) + 1800, i + 1);
    for (int i = 0; i < 12; i++) at += snprintf(full + at, sizeof full - at, "R\t%lld\t%c\tTask %d\n", mid, i % 3 ? 't' : 'm', i + 1);
    assert(send(full, 180, 1) && m.day.event_count == 12 && m.day.reminder_count == 12);
    day_at(NOW); run(30000); shot("screen-s0.ppm");
    uint32_t top = TOP, ev0 = EVENTS, ta0 = TASKS, mo0 = MORE;
    swipe(600, 400, 400 - 142); shot("screen-s1.ppm");
    uint32_t ta2 = TASKS;
    assert(TOP == top && EVENTS == ev0 && ta2 != ta0 && MORE != mo0);
    swipe(200, 400, 400 - 100); shot("screen-s2.ppm");
    assert(TOP == top && EVENTS != ev0 && TASKS == ta2);
    day_at(NOW + 5); run(100); assert(TASKS == ta2);                  // a refresh keeps the place
    run(16000); assert(TASKS == ta2);                                 // not yet back
    run(4000); lv_refr_now(NULL); assert(EVENTS == ev0 && TASKS == ta0 && MORE == mo0);   // 20 seconds: back to the top
    for (int i = 0; i < 12; i++) { swipe(600, 410, 220); swipe(200, 410, 220); }
    shot("screen-s3.ppm");                                           // the ends of both lists
    assert(ROW3(25) && ROW3(454));                                    // full, not just the last row
    uint32_t evz = EVENTS, taz = TASKS;
    swipe(600, 410, 220); swipe(200, 410, 220); assert(EVENTS == evz && TASKS == taz);
    m.day.reminder_count = 4; m.day.reminder_total = 4; m.day.event_count = 2;            // both lists get shorter
    day_at(NOW); run(1000); shot("screen-s4.ppm");
    assert(drawn(25, 355, 214, 280) && ROW3(454));
    uint32_t ev1 = EVENTS;
    swipe(200, 410, 220); swipe(400, 150, 50); assert(TOP == top && EVENTS == ev1);   // nothing to scroll there
    // Locked while a finger drags a scrolled list: gone, the finger does nothing, and unlocking starts at the top
    assert(send(full, 180, 1)); day_at(NOW); run(30000);
    swipe(600, 410, 220); press(600, 400, 330);
    idle_at(NOW, 0); shot("screen-s5.ppm");
    uint32_t locked = area(0, 800, 0, 480);
    press(600, 330, 250); press(200, 400, 250); touching = false; run(30000); lv_refr_now(NULL);
    assert(area(0, 800, 0, 480) == locked);
    day_at(NOW); run(100); shot("screen-s6.ppm"); assert(EVENTS == ev0 && TASKS == ta0 && MORE == mo0);
    // Four pages in a ring: month, calendar, normal, to do
    #define BODY area(0, 800, 108, 480)
    uint32_t pg[4]; pg[2] = BODY;
    RIGHT(300); pg[1] = BODY; shot("screen-g1.ppm");
    RIGHT(300); pg[0] = BODY; shot("screen-g0.ppm");
    RIGHT(300); pg[3] = BODY; shot("screen-g3.ppm");                  // past the first page: round to the last
    for (int i = 0; i < 4; i++) for (int k = 0; k < i; k++) assert(pg[i] != pg[k]);
    RIGHT(300); assert(BODY == pg[2]);
    LEFT(150); assert(BODY == pg[3]);                                 // over the meeting band too
    LEFT(300); assert(BODY == pg[0]);
    LEFT(440); assert(BODY == pg[1]);
    LEFT(300); assert(BODY == pg[2] && TOP == top);
    for (int i = 0; i < 9; i++) LEFT(300);
    assert(BODY == pg[3]);
    // The full pages scroll by whole rows to a full last window, and a sideways swipe leaves the lists alone
    swipe(400, 400, 400 - 104); uint32_t sc = BODY; assert(sc != pg[3]); shot("screen-g4.ppm");
    for (int i = 0; i < 4; i++) swipe(400, 420, 200);
    shot("screen-g5.ppm"); assert(drawn(62, 500, 408, 450));
    run(21000); lv_refr_now(NULL); assert(BODY == pg[2]);             // left alone: the normal page, at the top
    LEFT(300); assert(BODY == pg[3]);
    RIGHT(300); assert(BODY == pg[2]);
    // Months: up for the next, down for the last, and always this month on coming back
    RIGHT(300); RIGHT(300); assert(BODY == pg[0]);
    swipe(400, 400, 300); shot("screen-g6.ppm"); assert(BODY != pg[0]);
    swipe(400, 300, 400); assert(BODY == pg[0]);
    for (int i = 0; i < 34; i++) swipe(400, 300, 400);                // back to February 2024, a leap year
    shot("screen-g7.ppm");
    run(21000); lv_refr_now(NULL); assert(BODY == pg[2]);
    RIGHT(300); RIGHT(300); assert(BODY == pg[0]);
    // Locked on another page, and halfway through a slide: nothing private, swipes dead, normal page afterwards
    idle_at(NOW, 0); lv_refr_now(NULL); assert(area(0, 800, 0, 480) == locked);
    RIGHT(300); LEFT(300); swipe(400, 400, 300); assert(area(0, 800, 0, 480) == locked);
    day_at(NOW); run(100); assert(BODY == pg[2]);
    touching = true; for (int i = 0; i <= 6; i++) { finger.x = 250 + 50 * i; finger.y = 300; run(20); }
    idle_at(NOW, 0); lv_refr_now(NULL); assert(area(0, 800, 0, 480) == locked);
    touching = false; run(1000); lv_refr_now(NULL); assert(area(0, 800, 0, 480) == locked);
    day_at(NOW); run(100); assert(BODY == pg[2]);
    // A new minute keeps the page; the 5 minute heads-up brings back the normal one once the finger rests
    RIGHT(300); day_at(NOW + 60); run(100); lv_refr_now(NULL); assert(BODY != pg[2] && drawn(310, 600, 200, 240)); shot("screen-g8.ppm");
    int64_t s1 = NOW + 3600; day_at(s1 - 300); ui_pulse(s1 - 299, ms); run(4000); lv_refr_now(NULL);
    assert(drawn(25, 300, 145, 190) && !drawn(150, 300, 420, 465)); ui_pulse(s1 - 100, ms); shot("screen-g9.ppm");
    // An empty week
    m.day.event_count = m.day.reminder_count = m.day.reminder_total = 0; day_at(NOW); run(25000);
    RIGHT(300); shot("screen-ga.ppm"); LEFT(300); LEFT(300); shot("screen-gb.ppm"); LEFT(300); LEFT(300); LEFT(300);
    // The sample week: all-day and long names, Arabic too
    sample(); assert(send(text, 180, 1)); day_at(NOW); run(25000);
    RIGHT(300); shot("screen-gc.ppm"); RIGHT(300); shot("screen-gd.ppm"); RIGHT(300); shot("screen-ge.ppm");
    idle_at(NOW, 0);
    lv_mem_monitor_t mem; lv_mem_monitor(&mem);
    printf("drawing memory used at most: %u KB (pointers here are twice the chip's)\n", (unsigned)(mem.max_used / 1024));
    sample(); assert(send(text, 180, 1)); day_at(start - 299);
    ui_pulse(start - 299, 8000); ui_show_black(); assert(!ui_pulse(start - 299, 8100));   // locked: no pulse
    shot("screen-black.ppm");
    for (int i = 0; i < 800 * 480; i++) assert(fb[i] == 0);
    puts("all display tests passed");
}
