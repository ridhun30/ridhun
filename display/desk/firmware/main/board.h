#pragma once
#include <stdbool.h>
void board_init(void);          // screen, touch, drawing buffers; the light stays off
void board_light(bool on);
