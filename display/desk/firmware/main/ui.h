#pragma once
#include "lvgl.h"
#include "model.h"
void ui_init(void);
void ui_show_day(const day_t *d, int64_t now);
bool ui_pulse(int64_t now, uint32_t ms);  // call often while the day shows; true while it pulses
void ui_show_notice(int64_t start, int64_t now);  // while the PC is locked: times only
void ui_show_pairing(const char *code);   // NULL = no code yet
void ui_show_black(void);
