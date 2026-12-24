// The Bluetooth link: one paired PC, encrypted, writes only.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct {
    void (*connected)(bool on);                         // called on the Bluetooth task
    void (*code)(uint32_t code, bool on);               // show or hide the pairing code
    bool (*message)(const uint8_t *p, size_t n);
    uint8_t (*state)(void);                             // what the display still has
} link_callbacks_t;
void link_start(const link_callbacks_t *cb, bool forget_pc);
bool link_paired(void);
