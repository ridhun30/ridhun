// Waveshare ESP32-S3-Touch-LCD-4.3. Pins and timings from Espressif's own board file:
// ESP32_Display_Panel/src/board/supported/waveshare/BOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_4_3.h
#include "board.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

// The CH422G chip drives the backlight and the reset lines. It uses the address as a command.
#define EX_MODE 0x24
#define EX_OUT 0x38
#define TP_RST (1 << 1)
#define LIGHT (1 << 2)
#define LCD_RST (1 << 3)
#define SD_CS (1 << 4)
#define LINES 40
// The GT911 touch chip. Its interrupt pin, held low while the reset ends, picks address 0x5D.
#define TP_INT 4
#define TP_ADDR 0x5D
#define TP_ADDR_2 0x14
#define TP_STATUS 0x814E

static i2c_master_dev_handle_t ex_mode, ex_out;
static i2c_master_dev_handle_t touch;     // NULL = no touch chip answered; all else still works
static esp_lcd_panel_handle_t panel;

static void put(i2c_master_dev_handle_t dev, uint8_t v) {
    esp_err_t e = ESP_FAIL;
    for (int i = 0; i < 5 && e != ESP_OK; i++) e = i2c_master_transmit(dev, &v, 1, 50);
    ESP_ERROR_CHECK(e);         // restarts the board, which comes back with the light off
}

void board_light(bool on) { put(ex_out, TP_RST | LCD_RST | SD_CS | (on ? LIGHT : 0)); }

// Unlike the light, a touch that fails must never restart the display: it just counts as no finger.
static void read_touch(lv_indev_t *dev, lv_indev_data_t *out) {
    (void)dev;
    static int32_t x, y;
    static bool down;
    static const uint8_t reg[] = {TP_STATUS >> 8, TP_STATUS & 0xFF}, done[] = {TP_STATUS >> 8, TP_STATUS & 0xFF, 0};
    uint8_t b[6];               // status, finger number, x low, x high, y low, y high
    if (i2c_master_transmit_receive(touch, reg, sizeof reg, b, sizeof b, 10) != ESP_OK) down = false;
    else if (b[0] & 0x80) {     // a new reading; without one, the last still holds
        int fingers = b[0] & 0x0F;
        down = fingers >= 1 && fingers <= 5;
        if (down) {
            x = LV_CLAMP(0, b[2] | b[3] << 8, 799);
            y = LV_CLAMP(0, b[4] | b[5] << 8, 479);
        }
        i2c_master_transmit(touch, done, sizeof done, 10);
    }
    out->point.x = x;
    out->point.y = y;
    out->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick(void) { return esp_timer_get_time() / 1000; }

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    esp_lcd_panel_draw_bitmap(panel, a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);
    lv_display_flush_ready(d);
}

void board_init(void) {
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t bc = {
        .i2c_port = 0, .sda_io_num = 8, .scl_io_num = 9, .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bc, &bus));
    i2c_device_config_t dc = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .scl_speed_hz = 400000};
    dc.device_address = EX_MODE;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dc, &ex_mode));
    dc.device_address = EX_OUT;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dc, &ex_out));
    gpio_set_direction(TP_INT, GPIO_MODE_OUTPUT);
    gpio_set_level(TP_INT, 0);
    put(ex_out, SD_CS);         // light off, screen and touch in reset
    put(ex_mode, 0x01);         // pins are outputs
    vTaskDelay(pdMS_TO_TICKS(20));
    board_light(false);
    vTaskDelay(pdMS_TO_TICKS(120));
    gpio_set_direction(TP_INT, GPIO_MODE_INPUT);
    dc.device_address = i2c_master_probe(bus, TP_ADDR, 50) == ESP_OK ? TP_ADDR
                      : i2c_master_probe(bus, TP_ADDR_2, 50) == ESP_OK ? TP_ADDR_2 : 0;
    if (!dc.device_address || i2c_master_bus_add_device(bus, &dc, &touch) != ESP_OK) {
        touch = NULL;
        ESP_LOGW("board", "no touch chip found, the lists will not scroll");
    }

    esp_lcd_rgb_panel_config_t pc = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .data_width = 16, .bits_per_pixel = 16, .num_fbs = 1,
        .bounce_buffer_size_px = 800 * 10,
        .dma_burst_size = 64,
        .hsync_gpio_num = 46, .vsync_gpio_num = 3, .de_gpio_num = 5, .pclk_gpio_num = 7, .disp_gpio_num = -1,
        .data_gpio_nums = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40},
        .timings = {
            .pclk_hz = 16000000, .h_res = 800, .v_res = 480,
            .hsync_pulse_width = 4, .hsync_back_porch = 8, .hsync_front_porch = 8,
            .vsync_pulse_width = 4, .vsync_back_porch = 8, .vsync_front_porch = 8,
            .flags.pclk_active_neg = true,
        },
        .flags.fb_in_psram = true,
    };
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&pc, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

    lv_init();
    lv_tick_set_cb(tick);
    size_t size = 800 * LINES * 2;
    void *buf = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    assert(buf);
    lv_display_t *d = lv_display_create(800, 480);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_buffers(d, buf, NULL, size, LV_DISPLAY_RENDER_MODE_PARTIAL);
    if (touch) {
        lv_indev_t *in = lv_indev_create();
        lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(in, read_touch);
    }
}
