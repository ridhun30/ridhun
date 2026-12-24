// The 800 x 480 screen, in greys so it blends with the case and the desk.
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(font_clock)
LV_FONT_DECLARE(font_title)
LV_FONT_DECLARE(font_body)
LV_FONT_DECLARE(font_small)

#define BG 0x101214
#define BAND 0x2A2E32
#define BAND_BRIGHT 0x6A727A
#define RULE 0x4A5056
#define WHITE 0xF3F4F5
#define SOFT 0xAEB4BA
#define WARM 0xFFA071
#define ROWS 3
#define MARGIN 25
// The gentle heads-up: starts 5 minutes before a meeting, one slow pulse every 2 seconds, for 20 seconds
#define PULSE_BEFORE_S 300
#define PULSE_FOR_S 20
#define PULSE_MS 2000

typedef struct { lv_obj_t *title, *when, *box, *flap; } row_t;
static lv_obj_t *day_scr, *pair_scr, *black_scr, *band, *rule;
static lv_obj_t *clock_l, *weekday_l, *date_l, *lead_l, *next_l, *next_time_l, *foot_l, *more_l, *no_events_l, *no_rem_l;
static lv_obj_t *pair_title, *pair_code, *pair_help;
static int64_t next_start;     // the coming meeting in the band, 0 = none
static bool pulsing;
static row_t left[ROWS], right[ROWS];

static const char *DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *MONTHS[] = {"January", "February", "March", "April", "May", "June", "July",
                               "August", "September", "October", "November", "December"};

static lv_obj_t *screen(void) {
    lv_obj_t *s = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s, lv_color_hex(BG), 0);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    return s;
}

static lv_obj_t *box(lv_obj_t *p, int x, int y, int w, int h, uint32_t c) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(c), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

// Text direction follows the text itself; the side it sits on stays fixed.
static lv_obj_t *label(lv_obj_t *p, const lv_font_t *f, uint32_t c, int x, int y, int w, lv_text_align_t a) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    lv_obj_set_style_text_align(l, a, 0);
    lv_obj_set_style_base_dir(l, LV_BASE_DIR_AUTO, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, lv_font_get_line_height(f));
    lv_label_set_text(l, "");
    return l;
}

static void show(lv_obj_t *o, bool on) {
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void make_row(row_t *r, int x, int y, int w, bool mark) {
    int tx = mark ? x + 34 : x, tw = mark ? w - 34 : w;
    r->title = label(day_scr, &font_body, WHITE, tx, y, tw, LV_TEXT_ALIGN_LEFT);
    r->when = label(day_scr, &font_small, SOFT, tx, y + 31, tw, LV_TEXT_ALIGN_LEFT);
    if (!mark) return;
    r->box = box(day_scr, x, y + 14, 20, 16, BG);
    lv_obj_set_style_bg_opa(r->box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r->box, 2, 0);
    lv_obj_set_style_border_color(r->box, lv_color_hex(SOFT), 0);
    // The V that turns the box into an envelope
    static const lv_point_precise_t v[] = {{0, 0}, {10, 8}, {20, 0}};
    r->flap = lv_line_create(day_scr);
    lv_line_set_points(r->flap, v, 3);
    lv_obj_set_style_line_width(r->flap, 2, 0);
    lv_obj_set_style_line_color(r->flap, lv_color_hex(SOFT), 0);
    lv_obj_set_pos(r->flap, x, y + 15);
}

void ui_init(void) {
    black_scr = screen();
    lv_obj_set_style_bg_color(black_scr, lv_color_black(), 0);

    day_scr = screen();
    clock_l = label(day_scr, &font_clock, WHITE, MARGIN, 14, 300, LV_TEXT_ALIGN_LEFT);
    weekday_l = label(day_scr, &font_title, WHITE, 400, 18, 375, LV_TEXT_ALIGN_RIGHT);
    date_l = label(day_scr, &font_body, SOFT, 400, 61, 375, LV_TEXT_ALIGN_RIGHT);
    band = box(day_scr, 0, 108, 800, 92, BAND);
    lead_l = label(band, &font_small, SOFT, MARGIN, 3, 600, LV_TEXT_ALIGN_LEFT);
    next_l = label(band, &font_title, WHITE, MARGIN, 29, 610, LV_TEXT_ALIGN_LEFT);
    next_time_l = label(band, &font_title, WHITE, 650, 29, 125, LV_TEXT_ALIGN_RIGHT);
    rule = box(day_scr, 399, 220, 2, 205, RULE);
    for (int i = 0; i < ROWS; i++) {
        make_row(&left[i], MARGIN, 214 + i * 71, 355, false);
        make_row(&right[i], 420, 214 + i * 71, 355, true);
    }
    no_events_l = label(day_scr, &font_body, SOFT, MARGIN, 214, 355, LV_TEXT_ALIGN_LEFT);
    no_rem_l = label(day_scr, &font_body, SOFT, 420, 214, 355, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(no_events_l, "Nothing else this week");
    lv_label_set_text(no_rem_l, "No reminders");
    foot_l = label(day_scr, &font_small, SOFT, MARGIN, 441, 500, LV_TEXT_ALIGN_LEFT);
    more_l = label(day_scr, &font_small, SOFT, 540, 441, 235, LV_TEXT_ALIGN_RIGHT);

    pair_scr = screen();
    pair_title = label(pair_scr, &font_title, WHITE, 50, 90, 700, LV_TEXT_ALIGN_CENTER);
    pair_code = label(pair_scr, &font_clock, WHITE, 50, 175, 700, LV_TEXT_ALIGN_CENTER);
    pair_help = label(pair_scr, &font_body, SOFT, 50, 300, 700, LV_TEXT_ALIGN_CENTER);
    lv_screen_load(black_scr);
}

static void parts(int64_t t, struct tm *out) { time_t v = (time_t)t; gmtime_r(&v, out); }
static int64_t day_of(int64_t t) { return t / 86400; }

static void day_name(char *s, size_t n, int64_t t, int64_t now) {
    int64_t d = day_of(t) - day_of(now);
    struct tm tm;
    parts(t, &tm);
    if (d == 0) snprintf(s, n, "Today");
    else if (d == 1) snprintf(s, n, "Tomorrow");
    else if (d > 1 && d < 7) snprintf(s, n, "%s", DAYS[tm.tm_wday]);
    else snprintf(s, n, "%d %s", tm.tm_mday, MONTHS[tm.tm_mon]);
}

static void hhmm(char *s, size_t n, int64_t t) {
    struct tm tm;
    parts(t, &tm);
    snprintf(s, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
}

void ui_show_day(const day_t *d, int64_t now) {
    char a[96], b[48];
    struct tm tm;
    parts(now, &tm);
    hhmm(a, sizeof a, now);
    lv_label_set_text(clock_l, a);
    lv_label_set_text(weekday_l, DAYS[tm.tm_wday]);
    lv_label_set_text_fmt(date_l, "%d %s", tm.tm_mday, MONTHS[tm.tm_mon]);

    // The band shows the next meeting to start today, or the one running now if nothing else follows
    // within ten minutes. Events arrive sorted by start.
    int64_t minute = now - now % 60;
    int running = -1, next = -1;
    for (int i = 0; i < d->event_count; i++) {
        const event_t *e = &d->events[i];
        if (e->all_day || e->end <= now) continue;
        if (e->start <= now) running = i;
        else if (next < 0 && day_of(e->start) == day_of(now)) next = i;
    }
    int pick = running >= 0 && (next < 0 || d->events[next].start - minute > 600) ? running : next;
    next_start = pick >= 0 && pick == next ? d->events[pick].start : 0;
    if (pick >= 0) {
        const event_t *e = &d->events[pick];
        int mins = (int)((e->start - minute + 59) / 60);
        if (pick == running) {
            if (day_of(e->end) == day_of(now)) { hhmm(b, sizeof b, e->end); snprintf(a, sizeof a, "Now, until %s", b); }
            else snprintf(a, sizeof a, "Now");
        } else if (mins <= 60) snprintf(a, sizeof a, "In %d min", mins);
        else snprintf(a, sizeof a, "Next");
        lv_label_set_text(lead_l, a);
        lv_label_set_text(next_l, e->title);
        hhmm(b, sizeof b, e->start);
        lv_label_set_text(next_time_l, b);
        lv_obj_set_style_text_color(lead_l, lv_color_hex(pick == next && mins <= 5 ? WARM : SOFT), 0);
    } else {
        lv_label_set_text(lead_l, "Today");
        lv_label_set_text(next_l, "No more meetings");
        lv_label_set_text(next_time_l, "");
        lv_obj_set_style_text_color(lead_l, lv_color_hex(SOFT), 0);
    }

    int row = 0;
    for (int i = 0; i < d->event_count && row < ROWS; i++) {
        const event_t *e = &d->events[i];
        if (i == pick || e->end <= now) continue;
        bool now_on = e->start <= now;
        day_name(b, sizeof b, now_on ? now : e->start, now);
        if (e->all_day) snprintf(a, sizeof a, "%s, all day", b);
        else if (now_on) { hhmm(b, sizeof b, e->end); snprintf(a, sizeof a, "Now, until %s", b); }
        else { char t[8]; hhmm(t, sizeof t, e->start); snprintf(a, sizeof a, "%s, %s", b, t); }
        lv_label_set_text(left[row].title, e->title);
        lv_label_set_text(left[row].when, a);
        row++;
    }
    show(no_events_l, row == 0);
    for (int i = 0; i < ROWS; i++) { show(left[i].title, i < row); show(left[i].when, i < row); }

    for (int i = 0; i < ROWS; i++) {
        row_t *r = &right[i];
        bool on = i < d->reminder_count;
        show(r->title, on); show(r->when, on); show(r->box, on);
        show(r->flap, on && d->reminders[i].is_mail);
        if (!on) continue;
        const reminder_t *t = &d->reminders[i];
        bool late = t->due && day_of(t->due) < day_of(now);
        if (late) snprintf(b, sizeof b, "Overdue");
        else if (t->due) day_name(b, sizeof b, t->due, now);
        else snprintf(b, sizeof b, "No date");
        lv_label_set_text(r->title, t->title);
        lv_label_set_text_fmt(r->when, t->is_mail ? "%s, email" : "%s", b);
        lv_obj_set_style_text_color(r->when, lv_color_hex(late ? WARM : SOFT), 0);
    }
    show(no_rem_l, d->reminder_count == 0);

    hhmm(b, sizeof b, d->updated);
    if (d->note[0]) lv_label_set_text_fmt(foot_l, "%s (last read %s)", d->note, b);
    else lv_label_set_text_fmt(foot_l, "Updated %s", b);
    lv_obj_set_style_text_color(foot_l, lv_color_hex(d->note[0] ? WARM : SOFT), 0);
    int more = d->reminder_total - (d->reminder_count < ROWS ? d->reminder_count : ROWS);
    if (more > 0) lv_label_set_text_fmt(more_l, "+%d more", more); else lv_label_set_text(more_l, "");
    lv_screen_load(day_scr);
}

bool ui_pulse(int64_t now, uint32_t ms) {
    int64_t left_s = next_start - now;
    bool on = next_start && left_s <= PULSE_BEFORE_S && left_s > PULSE_BEFORE_S - PULSE_FOR_S;
    if (!on && !pulsing) return false;
    static uint32_t began;
    if (on && !pulsing) began = ms;
    uint32_t t = (ms - began) % PULSE_MS;
    // cosine from dark to bright and back, so nothing jumps
    int level = on ? (32767 - lv_trigo_cos((int16_t)(t * 360 / PULSE_MS))) * 255 / 65534 : 0;
    lv_obj_set_style_bg_color(band, lv_color_mix(lv_color_hex(BAND_BRIGHT), lv_color_hex(BAND), level), 0);
    pulsing = on;
    return on;
}

void ui_show_pairing(const char *code) {
    lv_label_set_text(pair_title, code ? "Type this code on your PC" : "Ready to pair");
    lv_label_set_text(pair_code, code ? code : "");
    lv_label_set_text(pair_help, code ? "" : "On your PC: Bluetooth settings, Add device, Desk Display");
    lv_screen_load(pair_scr);
}

void ui_show_notice(int64_t start, int64_t now) {
    char b[8];
    int mins = (int)((start - (now - now % 60) + 59) / 60);
    hhmm(b, sizeof b, start);
    lv_label_set_text_fmt(pair_title, "Meeting in %d min", mins);
    lv_label_set_text(pair_code, b);
    lv_label_set_text(pair_help, "");
    lv_screen_load(pair_scr);
}

// Also empties the labels, so no event name stays behind in memory
void ui_show_black(void) {
    next_start = 0;
    ui_pulse(0, 0);
    lv_obj_t *all[] = {next_l, next_time_l, lead_l, foot_l, more_l, pair_code};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) lv_label_set_text(all[i], "");
    for (int i = 0; i < ROWS; i++) {
        lv_label_set_text(left[i].title, ""); lv_label_set_text(left[i].when, "");
        lv_label_set_text(right[i].title, ""); lv_label_set_text(right[i].when, "");
    }
    lv_screen_load(black_scr);
}
