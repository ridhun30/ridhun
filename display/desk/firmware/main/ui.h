#pragma once
#include "lvgl.h"
#include "model.h"
void ui_init(void);
void ui_show_day(const day_t *d, int64_t now);
void ui_show_pairing(const char *code);   // NULL = no code yet
void ui_show_black(void);
