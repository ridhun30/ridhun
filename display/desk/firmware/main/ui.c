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
#define DIM 0x7C838A
#define WARM 0xFFA071
#define SEEN 3               // rows that fit; the rest of each list scrolls
#define ROW_H 71
#define BACK_TO_TOP_MS 20000 // untouched this long, both lists return to the top
#define MARGIN 25
// The gentle heads-up: starts 5 minutes before a meeting, one slow pulse every 2 seconds, for 20 seconds
#define PULSE_BEFORE_S 300
// The current prayer: orange with a countdown for its last 15 minutes, and a pulse at 15 and at 5 minutes
#define PRAYER_BEFORE_S 900
#define PULSE_FOR_S 20
#define PULSE_MS 2000

typedef struct { lv_obj_t *all, *title, *when, *box, *flap; } row_t;
static lv_obj_t *day_scr, *pair_scr, *black_scr, *band, *rule;
static lv_obj_t *clock_l, *weekday_l, *date_l, *prayer_l, *prayer2_l, *lead_l, *next_l, *next_time_l, *foot_l, *more_l, *no_events_l, *no_rem_l;
static lv_obj_t *all_name[5], *all_time[5];
static lv_obj_t *pair_title, *pair_code, *pair_help;
static int64_t next_start;     // the coming meeting in the band, 0 = none
static int64_t prayer_end;     // when the current prayer's time runs out, 0 = none
static bool pulsing, prayer_pulsing;
static bool pulse_meeting(int64_t now, uint32_t ms);
static row_t left[MAX_EVENTS], right[MAX_REMINDERS];
static lv_obj_t *events_v, *reminders_v;           // the two lists, each scrolled by its own side of the screen
static int reminder_count, reminder_total;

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
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

// A window on a list that a finger moves up and down, stopping on whole rows
static lv_obj_t *list(int x, int w) {
    lv_obj_t *o = box(day_scr, x, 210, w, SEEN * ROW_H, BG);
    lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(o, LV_DIR_VER);
    lv_obj_set_scroll_snap_y(o, LV_SCROLL_SNAP_START);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO);      // only when there is more to see
    lv_obj_set_style_width(o, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(o, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(o, lv_color_hex(DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(o, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_ver(o, 8, LV_PART_SCROLLBAR);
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

static void make_row(row_t *r, lv_obj_t *in, int i, int x, int w, bool mark) {
    lv_obj_t *p = r->all = box(in, 0, i * ROW_H, lv_obj_get_style_width(in, 0) - 12, ROW_H, BG);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    show(p, false);
    int y = 4, tx = mark ? x + 34 : x, tw = mark ? w - 34 : w;
    r->title = label(p, &font_body, WHITE, tx, y, tw, LV_TEXT_ALIGN_LEFT);
    r->when = label(p, &font_small, SOFT, tx, y + 31, tw, LV_TEXT_ALIGN_LEFT);
    if (!mark) return;
    r->box = box(p, x, y + 14, 20, 16, BG);
    lv_obj_set_style_bg_opa(r->box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r->box, 2, 0);
    lv_obj_set_style_border_color(r->box, lv_color_hex(SOFT), 0);
    // The V that turns the box into an envelope
    static const lv_point_precise_t v[] = {{0, 0}, {10, 8}, {20, 0}};
    r->flap = lv_line_create(p);
    lv_line_set_points(r->flap, v, 3);
    lv_obj_set_style_line_width(r->flap, 2, 0);
    lv_obj_set_style_line_color(r->flap, lv_color_hex(SOFT), 0);
    lv_obj_set_pos(r->flap, x, y + 15);
}

// "+9 more" counts what is below the last row in view, including what the PC did not send
static void show_more(void) {
    int past = (lv_obj_get_scroll_y(reminders_v) + ROW_H / 2) / ROW_H;
    if (past < 0) past = 0;
    int more = reminder_total - LV_MIN(past + SEEN, reminder_count);
    if (more > 0) lv_label_set_text_fmt(more_l, "+%d more", more); else lv_label_set_text(more_l, "");
}
static void on_scroll(lv_event_t *e) { (void)e; show_more(); }

static void lists_to_top(bool glide) {
    lv_obj_scroll_to_y(events_v, 0, glide ? LV_ANIM_ON : LV_ANIM_OFF);
    lv_obj_scroll_to_y(reminders_v, 0, glide ? LV_ANIM_ON : LV_ANIM_OFF);
}

// True while a finger or a glide moves something, so the caller can draw more often
bool ui_touch(void) {
    uint32_t idle = lv_display_get_inactive_time(NULL);
    static bool moved;
    if (idle < BACK_TO_TOP_MS) moved = true;
    else if (moved) { moved = false; lists_to_top(true); return true; }
    return idle < 1000 || lv_obj_is_scrolling(events_v) || lv_obj_is_scrolling(reminders_v);
}

void ui_init(void) {
    black_scr = screen();
    lv_obj_set_style_bg_color(black_scr, lv_color_black(), 0);

    day_scr = screen();
    clock_l = label(day_scr, &font_clock, WHITE, MARGIN, 14, 300, LV_TEXT_ALIGN_LEFT);
    weekday_l = label(day_scr, &font_title, WHITE, 260, 18, 280, LV_TEXT_ALIGN_CENTER);
    date_l = label(day_scr, &font_body, SOFT, 260, 61, 280, LV_TEXT_ALIGN_CENTER);
    prayer_l = label(day_scr, &font_title, WHITE, 530, 18, 245, LV_TEXT_ALIGN_RIGHT);
    prayer2_l = label(day_scr, &font_small, SOFT, 530, 65, 245, LV_TEXT_ALIGN_RIGHT);
    band = box(day_scr, 0, 108, 800, 92, BAND);
    lead_l = label(band, &font_small, SOFT, MARGIN, 3, 600, LV_TEXT_ALIGN_LEFT);
    next_l = label(band, &font_title, WHITE, MARGIN, 29, 610, LV_TEXT_ALIGN_LEFT);
    next_time_l = label(band, &font_title, WHITE, 650, 29, 125, LV_TEXT_ALIGN_RIGHT);
    rule = box(day_scr, 399, 220, 2, 205, RULE);
    events_v = list(0, 392);
    reminders_v = list(401, 399);
    for (int i = 0; i < MAX_EVENTS; i++) make_row(&left[i], events_v, i, MARGIN, 355, false);
    for (int i = 0; i < MAX_REMINDERS; i++) make_row(&right[i], reminders_v, i, 19, 355, true);
    lv_obj_add_event_cb(reminders_v, on_scroll, LV_EVENT_SCROLL, NULL);
    no_events_l = label(day_scr, &font_body, SOFT, MARGIN, 214, 355, LV_TEXT_ALIGN_LEFT);
    no_rem_l = label(day_scr, &font_body, SOFT, 420, 214, 355, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(no_events_l, "Nothing else this week");
    lv_label_set_text(no_rem_l, "No reminders");
    foot_l = label(day_scr, &font_small, SOFT, MARGIN, 441, 500, LV_TEXT_ALIGN_LEFT);
    more_l = label(day_scr, &font_small, SOFT, 540, 441, 235, LV_TEXT_ALIGN_RIGHT);

    for (int i = 0; i < 5; i++) {
        all_name[i] = label(day_scr, &font_body, DIM, 25 + i * 150, 270, 150, LV_TEXT_ALIGN_CENTER);
        all_time[i] = label(day_scr, &font_title, DIM, 25 + i * 150, 305, 150, LV_TEXT_ALIGN_CENTER);
    }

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

static const char *prayer_name(char k) {
    switch (k) {
    case 'f': return "Fajr";
    case 's': return "Sunrise";
    case 'd': return "Dhuhr";
    case 'a': return "Asr";
    case 'm': return "Maghrib";
    case 'i': return "Isha";
    default: return "";
    }
}

// The current prayer with the one after it. Between sunrise and Dhuhr no prayer is current,
// so the coming one shows instead.
static void show_prayer(const prayers_t *d, int64_t now) {
    const prayer_t *cur = NULL, *next = NULL;
    char t[8];
    uint32_t color = WHITE;
    prayer_end = 0;
    for (int i = 0; i < d->count && !next; i++) {
        if (d->items[i].at <= now) cur = &d->items[i]; else next = &d->items[i];
    }
    if (cur && next && cur->kind != 's') {
        hhmm(t, sizeof t, cur->at);
        lv_label_set_text_fmt(prayer_l, "%s %s", prayer_name(cur->kind), t);
        hhmm(t, sizeof t, next->at);
        prayer_end = next->at;
        int mins = (int)((next->at - (now - now % 60) + 59) / 60);
        if (mins <= PRAYER_BEFORE_S / 60) {
            lv_label_set_text_fmt(prayer2_l, "Ends in %d min", mins);
            color = WARM;
        } else lv_label_set_text_fmt(prayer2_l, next->kind == 's' ? "%s %s" : "Next: %s %s", prayer_name(next->kind), t);
    } else if (next) {
        hhmm(t, sizeof t, next->at);
        lv_label_set_text_fmt(prayer_l, "%s %s", prayer_name(next->kind), t);
        lv_label_set_text(prayer2_l, "Next prayer");
    } else {
        lv_label_set_text(prayer_l, "");
        lv_label_set_text(prayer2_l, "");
    }
    lv_obj_set_style_text_color(prayer_l, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(prayer2_l, lv_color_hex(color == WARM ? WARM : SOFT), 0);
}

// Clock, date and prayer: the same with and without the PC
static void show_top(const prayers_t *p, int64_t now) {
    char a[8];
    struct tm tm;
    parts(now, &tm);
    hhmm(a, sizeof a, now);
    lv_label_set_text(clock_l, a);
    lv_label_set_text(weekday_l, DAYS[tm.tm_wday]);
    lv_label_set_text_fmt(date_l, "%d %s", tm.tm_mday, MONTHS[tm.tm_mon]);
    show_prayer(p, now);
}

static void clear_row(row_t *r) {
    lv_label_set_text(r->title, ""); lv_label_set_text(r->when, "");
    show(r->all, false);
}

static void clear_private(void) {
    reminder_count = reminder_total = 0;         // before the scroll, which counts them
    lv_indev_reset(NULL, NULL);                  // a finger still on the glass lets go of the list
    lists_to_top(false);
    lv_obj_t *all[] = {next_l, next_time_l, lead_l, foot_l, more_l, pair_code};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) lv_label_set_text(all[i], "");
    for (int i = 0; i < MAX_EVENTS; i++) clear_row(&left[i]);
    for (int i = 0; i < MAX_REMINDERS; i++) clear_row(&right[i]);
    show(events_v, false); show(reminders_v, false);
    show(no_events_l, false); show(no_rem_l, false); show(rule, false);
    next_start = 0;
    pulse_meeting(0, 0);
}

// PC locked, off or away: clock and prayers only, plus "Meeting in 5 min" without its name
void ui_show_idle(const prayers_t *p, int64_t now, int64_t notice) {
    char b[8];
    clear_private();
    show_top(p, now);
    show(band, notice > now);
    if (notice > now) {
        lv_label_set_text(lead_l, "PC locked");
        lv_label_set_text_fmt(next_l, "Meeting in %d min", (int)((notice - (now - now % 60) + 59) / 60));
        hhmm(b, sizeof b, notice);
        lv_label_set_text(next_time_l, b);
        lv_obj_set_style_text_color(lead_l, lv_color_hex(SOFT), 0);
    }
    const prayer_t *cur = NULL;
    for (int i = 0; i < p->count; i++) if (p->items[i].at <= now) cur = &p->items[i];
    int col = 0;
    for (int i = 0; i < p->count && col < 5; i++) {
        const prayer_t *t = &p->items[i];
        if (day_of(t->at) != day_of(now) || t->kind == 's') continue;
        hhmm(b, sizeof b, t->at);
        lv_label_set_text(all_name[col], prayer_name(t->kind));
        lv_label_set_text(all_time[col], b);
        uint32_t c = t == cur ? WHITE : DIM;
        lv_obj_set_style_text_color(all_name[col], lv_color_hex(c), 0);
        lv_obj_set_style_text_color(all_time[col], lv_color_hex(c), 0);
        col++;
    }
    for (int i = 0; i < 5; i++) { show(all_name[i], i < col); show(all_time[i], i < col); }
    lv_screen_load(day_scr);
}

// The last stop shows the last three rows, also when the list just got shorter
static void fit_list(lv_obj_t *v, row_t *rows, int n) {
    int last = LV_MAX(n - SEEN, 0);
    for (int i = 0; i < n; i++) {
        if (i <= last) lv_obj_add_flag(rows[i].all, LV_OBJ_FLAG_SNAPPABLE); else lv_obj_remove_flag(rows[i].all, LV_OBJ_FLAG_SNAPPABLE);
    }
    if (lv_obj_get_scroll_y(v) > last * ROW_H) {
        lv_indev_reset(NULL, NULL);
        lv_obj_scroll_to_y(v, last * ROW_H, LV_ANIM_OFF);
    }
    lv_obj_invalidate(v);        // rows redraw themselves, the scroll bar beside them does not
}

void ui_show_day(const day_t *d, const prayers_t *p, int64_t now) {
    char a[96], b[48];
    show_top(p, now);
    show(band, true); show(rule, true); show(events_v, true); show(reminders_v, true);
    for (int i = 0; i < 5; i++) { show(all_name[i], false); show(all_time[i], false); }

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
    for (int i = 0; i < d->event_count && row < MAX_EVENTS; i++) {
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
    for (int i = 0; i < MAX_EVENTS; i++) if (i < row) show(left[i].all, true); else clear_row(&left[i]);

    for (int i = 0; i < MAX_REMINDERS; i++) {
        row_t *r = &right[i];
        bool on = i < d->reminder_count;
        if (!on) { clear_row(r); continue; }
        show(r->all, true);
        show(r->flap, d->reminders[i].is_mail);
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
    reminder_count = d->reminder_count;
    reminder_total = d->reminder_total;
    lv_obj_update_layout(day_scr);
    fit_list(events_v, left, row);
    fit_list(reminders_v, right, reminder_count);
    show_more();
    lv_screen_load(day_scr);
}

static bool in_window(int64_t at, int64_t now, int before) {
    return at && at - now <= before && at - now > before - PULSE_FOR_S;
}

// 0 to 255 and back along a cosine, so nothing jumps
static int wave(uint32_t ms) {
    return (32767 - lv_trigo_cos((int16_t)(ms % PULSE_MS * 360 / PULSE_MS))) * 255 / 65534;
}

static bool pulse_prayer(int64_t now, uint32_t ms) {
    bool on = in_window(prayer_end, now, PRAYER_BEFORE_S) || in_window(prayer_end, now, PULSE_BEFORE_S);
    if (!on && !prayer_pulsing) return false;
    static uint32_t began;
    if (on && !prayer_pulsing) began = ms;
    lv_opa_t opa = on ? 255 - wave(ms - began) * 7 / 10 : 255;      // fades to about a third
    lv_obj_set_style_text_opa(prayer_l, opa, 0);
    lv_obj_set_style_text_opa(prayer2_l, opa, 0);
    prayer_pulsing = on;
    return on;
}

static bool pulse_meeting(int64_t now, uint32_t ms) {
    bool on = in_window(next_start, now, PULSE_BEFORE_S);
    if (!on && !pulsing) return false;
    static uint32_t began;
    if (on && !pulsing) began = ms;
    int level = on ? wave(ms - began) : 0;
    lv_obj_set_style_bg_color(band, lv_color_mix(lv_color_hex(BAND_BRIGHT), lv_color_hex(BAND), level), 0);
    pulsing = on;
    return on;
}

bool ui_pulse(int64_t now, uint32_t ms) {
    bool a = pulse_meeting(now, ms), b = pulse_prayer(now, ms);
    return a || b;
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
    clear_private();
    prayer_end = 0;
    pulse_prayer(0, 0);
    lv_screen_load(black_scr);
}
