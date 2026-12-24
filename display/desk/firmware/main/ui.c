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
#define FAINT 0x5C636A
#define WARM 0xFFA071
#define ITEMS LV_MAX(MAX_EVENTS, MAX_REMINDERS)
#define TOP_H 108             // clock, date and prayer, the same on every page
#define BACK_MS 20000         // untouched this long: back to the normal page, lists at the top
#define SLIDE_MS 180
#define MARGIN 25
// The gentle heads-up: starts 5 minutes before a meeting, one slow pulse every 2 seconds, for 20 seconds
#define PULSE_BEFORE_S 300
// The current prayer: orange with a countdown for its last 15 minutes, and a pulse at 15 and at 5 minutes
#define PRAYER_BEFORE_S 900
#define PULSE_FOR_S 20
#define PULSE_MS 2000

typedef struct { lv_obj_t *all, *title, *when, *note, *box, *flap; } row_t;
// A list that a finger moves up and down: `seen` rows fit, the rest scrolls
typedef struct { lv_obj_t *v, *more; row_t rows[ITEMS]; int seen, row_h, n, total; } list_t;
// The pages from left to right. Swiping past either end goes round to the other.
enum { MONTH, AGENDA, HOME, TODO, PAGES };
static lv_obj_t *day_scr, *pair_scr, *black_scr, *band, *rule;
static lv_obj_t *clock_l, *weekday_l, *date_l, *prayer_l, *prayer2_l, *lead_l, *next_l, *next_time_l, *foot_l, *no_events_l, *no_rem_l;
static lv_obj_t *all_name[5], *all_time[5];
static lv_obj_t *pair_title, *pair_code, *pair_help;
static int64_t next_start;     // the coming meeting in the band, 0 = none
static int64_t prayer_end;     // when the current prayer's time runs out, 0 = none
static bool pulsing, prayer_pulsing;
static bool pulse_meeting(int64_t now, uint32_t ms);
static list_t left = {.seen = 3, .row_h = 71}, right = {.seen = 3, .row_h = 71};      // on the normal page, side by side
static list_t agenda = {.seen = 6, .row_h = 52}, todo = {.seen = 6, .row_h = 52};     // on pages of their own
static list_t *const LISTS[] = {&left, &right, &agenda, &todo};
#define EACH_LIST(l) for (list_t *const *l = LISTS; l < LISTS + 4; l++)
static lv_obj_t *stage, *pages[PAGES], *page_dots[PAGES];
static int page = HOME;
static bool open_now;          // the PC is unlocked and its day is showing: only then do swipes count
static lv_obj_t *month_l, *cell[42], *today_dot, *busy_dot[8], *no_agenda_l, *no_todo_l, *agenda_lead;
static int64_t today;          // days since 1970
static uint8_t busy;           // bit n: something on the calendar n days from today
static int month_off;          // months away from this one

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
static lv_obj_t *list(list_t *l, lv_obj_t *p, int x, int y, int w) {
    lv_obj_t *o = l->v = box(p, x, y, w, l->seen * l->row_h, BG);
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

static lv_obj_t *row_box(list_t *l, int i) {
    lv_obj_t *p = l->rows[i].all = box(l->v, 0, i * l->row_h, lv_obj_get_style_width(l->v, 0), l->row_h, BAND);
    lv_obj_set_style_bg_opa(p, LV_OPA_TRANSP, 0);
    show(p, false);
    return p;
}

// A box for a task, an envelope for an email
static void make_mark(row_t *r, int x, int y) {
    lv_obj_t *p = r->all;
    r->box = box(p, x, y, 20, 16, BG);
    lv_obj_set_style_bg_opa(r->box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r->box, 2, 0);
    lv_obj_set_style_border_color(r->box, lv_color_hex(SOFT), 0);
    // The V that turns the box into an envelope
    static const lv_point_precise_t v[] = {{0, 0}, {10, 8}, {20, 0}};
    r->flap = lv_line_create(p);
    lv_line_set_points(r->flap, v, 3);
    lv_obj_set_style_line_width(r->flap, 2, 0);
    lv_obj_set_style_line_color(r->flap, lv_color_hex(SOFT), 0);
    lv_obj_set_pos(r->flap, x, y + 1);
}

// Two lines: the name, and when
static void make_row(list_t *l, int i, int x, int w, bool mark) {
    row_t *r = &l->rows[i];
    lv_obj_t *p = row_box(l, i);
    int y = 4, tx = mark ? x + 34 : x, tw = mark ? w - 34 : w;
    r->title = label(p, &font_body, WHITE, tx, y, tw, LV_TEXT_ALIGN_LEFT);
    r->when = label(p, &font_small, SOFT, tx, y + 31, tw, LV_TEXT_ALIGN_LEFT);
    if (mark) make_mark(r, x, y + 14);
}

// One line, for the full pages
static void make_wide_row(list_t *l, int i, bool mark) {
    row_t *r = &l->rows[i];
    lv_obj_t *p = row_box(l, i);
    if (mark) {
        make_mark(r, MARGIN, 18);
        r->title = label(p, &font_body, WHITE, 62, 2, 520, LV_TEXT_ALIGN_LEFT);
        r->when = label(p, &font_small, SOFT, 595, 5, 180, LV_TEXT_ALIGN_RIGHT);
    } else {
        r->when = label(p, &font_small, SOFT, MARGIN, 5, 125, LV_TEXT_ALIGN_LEFT);
        r->note = label(p, &font_small, SOFT, 155, 5, 145, LV_TEXT_ALIGN_LEFT);
        r->title = label(p, &font_body, WHITE, 310, 2, 465, LV_TEXT_ALIGN_LEFT);
    }
}

// "+9 more" counts what is below the last row in view, including what the PC did not send
static void show_more(list_t *l) {
    if (!l->more) return;
    int past = LV_MAX((lv_obj_get_scroll_y(l->v) + l->row_h / 2) / l->row_h, 0);
    int more = l->total - LV_MIN(past + l->seen, l->n);
    if (more > 0) lv_label_set_text_fmt(l->more, "+%d more", more); else lv_label_set_text(l->more, "");
}
static void on_scroll(lv_event_t *e) { show_more(lv_event_get_user_data(e)); }

static void lists_to_top(bool glide) {
    EACH_LIST(l) lv_obj_scroll_to_y((*l)->v, 0, glide ? LV_ANIM_ON : LV_ANIM_OFF);
}

// Day number of the first of a month; m may be outside 0 to 11
static int64_t month_start(int y, int m) {
    y += m / 12; m %= 12;
    if (m < 0) { m += 12; y--; }
    y -= m < 2;                                  // count years from March, so leap days come last
    int64_t era = y / 400, yoe = y - era * 400, doy = (153 * ((m + 10) % 12) + 2) / 5;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

static void draw_month(void) {
    time_t t = (time_t)(today * 86400);
    struct tm tm;
    gmtime_r(&t, &tm);
    int64_t first = month_start(tm.tm_year + 1900, tm.tm_mon + month_off);
    int64_t after = month_start(tm.tm_year + 1900, tm.tm_mon + month_off + 1);
    int64_t d = first - (first + 3) % 7;         // the Monday on or before the first
    t = (time_t)(first * 86400);
    gmtime_r(&t, &tm);
    lv_label_set_text_fmt(month_l, "%s %d", MONTHS[tm.tm_mon], tm.tm_year + 1900);
    show(today_dot, false);
    for (int i = 0; i < 8; i++) show(busy_dot[i], false);
    for (int i = 0; i < 42; i++, d++) {
        bool in = d >= first && d < after;
        int x = MARGIN + i % 7 * 107, y = 63 + i / 7 * 46;
        t = (time_t)(d * 86400);
        gmtime_r(&t, &tm);
        lv_label_set_text_fmt(cell[i], "%d", tm.tm_mday);
        bool dot = in && d >= today && d < today + 8 && busy >> (d - today) & 1;
        lv_obj_set_y(cell[i], y - (dot ? 8 : 3));
        lv_obj_set_style_text_color(cell[i], lv_color_hex(!in ? FAINT : d == today ? BG : WHITE), 0);
        if (in && d == today) { lv_obj_set_pos(today_dot, x + 32, y); show(today_dot, true); }
        if (dot) {
            lv_obj_t *o = busy_dot[d - today];
            lv_obj_set_pos(o, x + 51, y + 34);
            lv_obj_set_style_bg_color(o, lv_color_hex(d == today ? BG : SOFT), 0);
            show(o, true);
        }
    }
}

static void slide(void *o, int32_t x) { lv_obj_set_x(o, x); }

// Ends any slide: the current page in place, the others out of sight
static void settle(void) {
    for (int i = 0; i < PAGES; i++) {
        lv_anim_delete(pages[i], slide);
        lv_obj_set_x(pages[i], 0);
        show(pages[i], i == page);
        lv_obj_set_style_bg_color(page_dots[i], lv_color_hex(i == page ? WHITE : RULE), 0);
    }
}
static void slid(lv_anim_t *a) { (void)a; settle(); }

// The new page slides over the old one: from the right with side 1, from the left with -1, 0 = at once
static void go(int to, int side) {
    settle();
    if (to == page) return;
    lv_obj_t *old = pages[page];
    page = to;
    settle();
    if (!side) return;
    show(old, true);
    lv_obj_move_foreground(pages[to]);
    lv_obj_set_x(pages[to], side * 800);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, pages[to]);
    lv_anim_set_exec_cb(&a, slide);
    lv_anim_set_values(&a, side * 800, 0);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_completed_cb(&a, slid);
    lv_anim_start(&a);
}

static void go_home(bool glide) {
    go(HOME, !glide ? 0 : page < HOME ? 1 : -1);
    lists_to_top(glide);
    if (month_off) { month_off = 0; draw_month(); }
}

static void on_swipe(lv_event_t *e) {
    (void)e;
    if (!open_now) return;
    lv_indev_t *in = lv_indev_active();
    lv_dir_t dir = lv_indev_get_gesture_dir(in);
    if (dir == LV_DIR_LEFT) go((page + 1) % PAGES, 1);
    else if (dir == LV_DIR_RIGHT) go((page + PAGES - 1) % PAGES, -1);
    else if (page == MONTH) { month_off += dir == LV_DIR_TOP ? 1 : -1; draw_month(); }
    else return;
    lv_indev_wait_release(in);                   // one swipe, one step
}

// True while a finger, a list or a page moves, so the caller can draw more often
bool ui_touch(void) {
    uint32_t idle = lv_display_get_inactive_time(NULL);
    static bool moved;
    if (idle < BACK_MS) moved = true;
    else if (moved) { moved = false; go_home(open_now); return true; }
    if (pulsing && page != HOME && idle > 3000) go_home(true);       // the 5 minute heads-up is on the normal page
    return idle < 1000 || lv_anim_count_running();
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
    stage = box(day_scr, 0, TOP_H, 800, 480 - TOP_H, BG);
    for (int i = 0; i < PAGES; i++) pages[i] = box(stage, 0, 0, 800, 480 - TOP_H, BG);
    lv_obj_t *home = pages[HOME];
    band = box(home, 0, 0, 800, 92, BAND);
    lead_l = label(band, &font_small, SOFT, MARGIN, 3, 600, LV_TEXT_ALIGN_LEFT);
    next_l = label(band, &font_title, WHITE, MARGIN, 29, 610, LV_TEXT_ALIGN_LEFT);
    next_time_l = label(band, &font_title, WHITE, 650, 29, 125, LV_TEXT_ALIGN_RIGHT);
    rule = box(home, 399, 112, 2, 205, RULE);
    list(&left, home, 0, 102, 392);
    list(&right, home, 401, 102, 399);
    list(&agenda, pages[AGENDA], 0, 38, 800);
    list(&todo, pages[TODO], 0, 38, 800);
    for (int i = 0; i < ITEMS; i++) {
        make_row(&left, i, MARGIN, 355, false);
        make_row(&right, i, 19, 355, true);
        make_wide_row(&agenda, i, false);
        make_wide_row(&todo, i, true);
    }
    lv_label_set_text(label(pages[AGENDA], &font_small, SOFT, MARGIN, 5, 300, LV_TEXT_ALIGN_LEFT), "Calendar");
    lv_label_set_text(label(pages[TODO], &font_small, SOFT, MARGIN, 5, 300, LV_TEXT_ALIGN_LEFT), "To do");
    no_agenda_l = label(pages[AGENDA], &font_body, SOFT, MARGIN, 48, 700, LV_TEXT_ALIGN_LEFT);
    no_todo_l = label(pages[TODO], &font_body, SOFT, MARGIN, 48, 700, LV_TEXT_ALIGN_LEFT);
    agenda_lead = label(pages[AGENDA], &font_small, SOFT, 630, 5, 145, LV_TEXT_ALIGN_RIGHT);
    lv_label_set_text(no_agenda_l, "Nothing this week");
    lv_label_set_text(no_todo_l, "No reminders");
    todo.more = label(pages[TODO], &font_small, SOFT, 540, 5, 235, LV_TEXT_ALIGN_RIGHT);

    lv_obj_t *mo = pages[MONTH];
    month_l = label(mo, &font_body, WHITE, MARGIN, 0, 400, LV_TEXT_ALIGN_LEFT);
    static const char *const WEEK[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
    for (int i = 0; i < 7; i++) lv_label_set_text(label(mo, &font_small, SOFT, MARGIN + i * 107, 34, 107, LV_TEXT_ALIGN_CENTER), WEEK[i]);
    today_dot = box(mo, 0, 0, 43, 43, WHITE);
    lv_obj_set_style_radius(today_dot, LV_RADIUS_CIRCLE, 0);
    for (int i = 0; i < 42; i++) cell[i] = label(mo, &font_body, WHITE, MARGIN + i % 7 * 107, 0, 107, LV_TEXT_ALIGN_CENTER);
    for (int i = 0; i < 8; i++) {
        busy_dot[i] = box(mo, 0, 0, 6, 6, SOFT);
        lv_obj_set_style_radius(busy_dot[i], LV_RADIUS_CIRCLE, 0);
    }
    no_events_l = label(home, &font_body, SOFT, MARGIN, 106, 355, LV_TEXT_ALIGN_LEFT);
    no_rem_l = label(home, &font_body, SOFT, 420, 106, 355, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(no_events_l, "Nothing else this week");
    lv_label_set_text(no_rem_l, "No reminders");
    foot_l = label(home, &font_small, SOFT, MARGIN, 333, 500, LV_TEXT_ALIGN_LEFT);
    right.more = label(home, &font_small, SOFT, 540, 333, 235, LV_TEXT_ALIGN_RIGHT);
    EACH_LIST(l) lv_obj_add_event_cb((*l)->v, on_scroll, LV_EVENT_SCROLL, *l);
    for (int i = 0; i < PAGES; i++) {
        page_dots[i] = box(day_scr, 372 + i * 16, 468, 7, 7, RULE);
        lv_obj_set_style_radius(page_dots[i], LV_RADIUS_CIRCLE, 0);
    }
    settle();
    lv_obj_add_event_cb(day_scr, on_swipe, LV_EVENT_GESTURE, NULL);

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
    if (r->note) lv_label_set_text(r->note, "");
    show(r->all, false);
}

static void clear_private(void) {
    open_now = false;
    busy = 0;
    EACH_LIST(l) (*l)->n = (*l)->total = 0;      // before the scroll, which counts them
    lv_indev_reset(NULL, NULL);                  // a finger still on the glass lets go of the list
    go_home(false);
    draw_month();
    lv_obj_t *all[] = {next_l, next_time_l, lead_l, foot_l, right.more, todo.more, pair_code};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) lv_label_set_text(all[i], "");
    EACH_LIST(l) { for (int i = 0; i < ITEMS; i++) clear_row(&(*l)->rows[i]); show((*l)->v, false); }
    for (int i = 0; i < PAGES; i++) show(page_dots[i], false);
    lv_label_set_text(agenda_lead, "");
    show(no_events_l, false); show(no_rem_l, false); show(no_agenda_l, false); show(no_todo_l, false); show(rule, false);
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

// Shows the first n rows. The last stop shows a full window, also when the list just got shorter.
static void fit_list(list_t *l, int n, int total) {
    int last = LV_MAX(n - l->seen, 0);
    l->n = n;
    l->total = total;
    for (int i = 0; i < ITEMS; i++) {
        lv_obj_t *o = l->rows[i].all;
        if (i >= n) { clear_row(&l->rows[i]); continue; }
        show(o, true);
        if (i <= last) lv_obj_add_flag(o, LV_OBJ_FLAG_SNAPPABLE); else lv_obj_remove_flag(o, LV_OBJ_FLAG_SNAPPABLE);
    }
    lv_obj_update_layout(l->v);
    if (lv_obj_get_scroll_y(l->v) > last * l->row_h) {
        lv_indev_reset(NULL, NULL);
        lv_obj_scroll_to_y(l->v, last * l->row_h, LV_ANIM_OFF);
    }
    lv_obj_invalidate(l->v);     // rows redraw themselves, the scroll bar beside them does not
    show_more(l);
}

// The calendar page: every meeting in order, with the one from the band highlighted
static void fill_agenda(const day_t *d, int64_t now, int pick, const char *lead, uint32_t lead_color) {
    int n = 0;
    int64_t last_day = -1;
    for (int i = 0; i < d->event_count; i++) {
        const event_t *e = &d->events[i];
        if (e->end <= now) continue;
        row_t *r = &agenda.rows[n++];
        char a[48], from[8], to[8];
        int64_t day = LV_MAX(day_of(e->start), day_of(now));
        day_name(a, sizeof a, day * 86400, now);
        lv_label_set_text(r->when, day == last_day ? "" : a);
        last_day = day;
        hhmm(from, sizeof from, e->start);
        hhmm(to, sizeof to, e->end);
        bool starts = day_of(e->start) == day, ends = day_of(e->end) == day;
        if (e->all_day || (!starts && !ends)) snprintf(a, sizeof a, "All day");
        else if (starts && ends) snprintf(a, sizeof a, "%s – %s", from, to);
        else snprintf(a, sizeof a, starts ? "From %s" : "Until %s", starts ? from : to);
        lv_label_set_text(r->note, a);
        lv_label_set_text(r->title, e->title);
        lv_obj_set_width(r->title, i == pick ? 310 : 465);
        lv_obj_set_style_bg_opa(r->all, i == pick ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        if (i == pick) {
            lv_obj_set_parent(agenda_lead, r->all);
            lv_label_set_text(agenda_lead, lead);
            lv_obj_set_style_text_color(agenda_lead, lv_color_hex(lead_color), 0);
        }
    }
    show(agenda_lead, pick >= 0);
    fit_list(&agenda, n, n);
    show(no_agenda_l, n == 0);
    today = day_of(now);
    busy = 0;
    for (int i = 0; i < d->event_count; i++) for (int k = 0; k < 8; k++) {
        const event_t *e = &d->events[i];
        if (e->start < (today + k + 1) * 86400 && LV_MAX(e->end, e->start + 1) > (today + k) * 86400) busy |= 1 << k;
    }
    draw_month();
}

void ui_show_day(const day_t *d, const prayers_t *p, int64_t now) {
    char a[96], b[48];
    show_top(p, now);
    show(band, true); show(rule, true);
    EACH_LIST(l) show((*l)->v, true);
    for (int i = 0; i < PAGES; i++) show(page_dots[i], true);
    open_now = true;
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

    bool soon = next_start && next_start - minute <= 300;
    fill_agenda(d, now, pick, pick >= 0 && pick == running ? "Now" : lv_label_get_text(lead_l), soon ? WARM : SOFT);

    int row = 0;
    for (int i = 0; i < d->event_count && row < MAX_EVENTS; i++) {
        const event_t *e = &d->events[i];
        if (i == pick || e->end <= now) continue;
        bool now_on = e->start <= now;
        day_name(b, sizeof b, now_on ? now : e->start, now);
        if (e->all_day) snprintf(a, sizeof a, "%s, all day", b);
        else if (now_on) { hhmm(b, sizeof b, e->end); snprintf(a, sizeof a, "Now, until %s", b); }
        else { char t[8]; hhmm(t, sizeof t, e->start); snprintf(a, sizeof a, "%s, %s", b, t); }
        lv_label_set_text(left.rows[row].title, e->title);
        lv_label_set_text(left.rows[row].when, a);
        row++;
    }
    show(no_events_l, row == 0);
    fit_list(&left, row, row);

    for (int i = 0; i < d->reminder_count; i++) {
        const reminder_t *t = &d->reminders[i];
        bool late = t->due && day_of(t->due) < day_of(now);
        if (late) snprintf(b, sizeof b, "Overdue");
        else if (t->due) day_name(b, sizeof b, t->due, now);
        else snprintf(b, sizeof b, "No date");
        row_t *both[] = {&right.rows[i], &todo.rows[i]};
        for (int k = 0; k < 2; k++) {
            row_t *r = both[k];
            lv_label_set_text(r->title, t->title);
            lv_label_set_text_fmt(r->when, t->is_mail ? "%s, email" : "%s", b);
            lv_obj_set_style_text_color(r->when, lv_color_hex(late ? WARM : SOFT), 0);
            show(r->flap, t->is_mail);
        }
    }
    fit_list(&right, d->reminder_count, d->reminder_total);
    fit_list(&todo, d->reminder_count, d->reminder_total);
    show(no_rem_l, d->reminder_count == 0); show(no_todo_l, d->reminder_count == 0);

    hhmm(b, sizeof b, d->updated);
    if (d->note[0]) lv_label_set_text_fmt(foot_l, "%s (last read %s)", d->note, b);
    else lv_label_set_text_fmt(foot_l, "Updated %s", b);
    lv_obj_set_style_text_color(foot_l, lv_color_hex(d->note[0] ? WARM : SOFT), 0);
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
