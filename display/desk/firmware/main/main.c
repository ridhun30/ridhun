#include <stdio.h>
#include <string.h>
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "link.h"
#include "model.h"
#include "nvs_flash.h"
#include "ui.h"

#define RESET_PLUGS 5            // unplugged and replugged this often, within 4 seconds each: forget the PC

static model_t *model;           // shared by the Bluetooth task and the screen loop, under this lock
static SemaphoreHandle_t lock;
static bool code_on;
static uint32_t code;

static uint32_t now_ms(void) { return esp_timer_get_time() / 1000; }
static void take(void) { xSemaphoreTake(lock, portMAX_DELAY); }
static void give(void) { xSemaphoreGive(lock); }

static void on_connected(bool on) { if (!on) { take(); model_wipe(model); give(); } }
static void on_code(uint32_t c, bool on) { take(); code = c; code_on = on; give(); }
static bool on_message(const uint8_t *p, size_t n) { take(); bool ok = model_message(model, p, n, now_ms()); give(); return ok; }
// Bit 0: has the day. Bit 1: has prayer times for at least the next month.
static uint8_t on_state(void) {
    take();
    int64_t today = model_now(model, now_ms()) / 86400;
    uint8_t v = model->has_data | (today >= model->table_day && today + 30 < model->table_day + model->table_rows) << 1;
    give();
    return v;
}

static uint8_t count_plugs(nvs_handle_t h) {
    uint8_t n = 0;
    nvs_get_u8(h, "plugs", &n);
    nvs_set_u8(h, "plugs", ++n >= RESET_PLUGS ? 0 : n);
    nvs_commit(h);
    return n;
}

void app_main(void) {
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        e = nvs_flash_init();
    }
    ESP_ERROR_CHECK(e);
    nvs_handle_t nvs;
    ESP_ERROR_CHECK(nvs_open("desk", NVS_READWRITE, &nvs));
    bool forget = esp_reset_reason() == ESP_RST_POWERON && count_plugs(nvs) >= RESET_PLUGS;

    lock = xSemaphoreCreateMutex();
    model = heap_caps_calloc(1, sizeof *model, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    assert(lock && model);
    model_init(model);
    board_init();
    ui_init();
    lv_refr_now(NULL);
    static const link_callbacks_t callbacks = {on_connected, on_code, on_message, on_state};
    link_start(&callbacks, forget);
    ESP_ERROR_CHECK(esp_task_wdt_add(NULL));

    enum { BLACK, PAIRING, CODE, DAY, NOTICE, IDLE } shown = BLACK;
    uint32_t revision = 0, started = now_ms();
    int64_t minute = -1;
    static day_t day;
    static prayers_t prayers;
    bool plugs_open = true;
    for (;;) {
        esp_task_wdt_reset();
        uint32_t t = now_ms();
        if (plugs_open && t - started > 4000) { nvs_set_u8(nvs, "plugs", 0); nvs_commit(nvs); plugs_open = false; }

        take();
        model_tick(model, t);
        bool has = model->has_data, show_code = code_on;
        uint32_t rev = model->revision, c = code;
        int64_t now = model_now(model, t), notice = model->notice_start;
        bool redraw = has && (shown != DAY || rev != revision || now / 60 != minute);
        if (redraw) day = model->day;
        bool idle = model_prayers(model, now, &prayers);
        give();

        if (has) {
            if (redraw) {
                ui_show_day(&day, &prayers, now);
                memset(&day, 0, sizeof day);
                lv_refr_now(NULL);
                revision = rev;
                minute = now / 60;
                if (shown != DAY) board_light(true);
                shown = DAY;
            }
            ui_pulse(now, t);
        } else if (idle && !show_code) {
            if (shown != IDLE || rev != revision || now / 60 != minute) {
                ui_show_idle(&prayers, now, notice);
                lv_refr_now(NULL);
                revision = rev;
                minute = now / 60;
                if (shown == BLACK) board_light(true);
                shown = IDLE;
            }
            ui_pulse(now, t);
        } else if (notice > now) {
            if (shown != NOTICE || rev != revision || now / 60 != minute) {
                ui_show_black();                 // empties the event labels first
                ui_show_notice(notice, now);
                lv_refr_now(NULL);
                revision = rev;
                minute = now / 60;
                if (shown != NOTICE) board_light(true);
                shown = NOTICE;
            }
        } else if (show_code || (!link_paired() && t - started > 1500)) {
            int want = show_code ? CODE : PAIRING;
            if (shown != want) {
                char s[8];
                snprintf(s, sizeof s, "%03u %03u", (unsigned)(c / 1000 % 1000), (unsigned)(c % 1000));
                ui_show_black();                 // empties the event labels first
                ui_show_pairing(show_code ? s : NULL);
                lv_refr_now(NULL);
                board_light(true);
                shown = want;
            }
        } else if (shown != BLACK) {
            board_light(false);                  // light first: this is the part that must be quick
            ui_show_black();
            lv_refr_now(NULL);
            shown = BLACK;
        }
        lv_timer_handler();                      // reads the touch and moves the lists
        vTaskDelay(pdMS_TO_TICKS(ui_touch() && has ? 10 : has ? 20 : 50));
    }
}
