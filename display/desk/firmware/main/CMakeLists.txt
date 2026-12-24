idf_component_register(SRCS main.c model.c ui.c board.c link.c font_clock.c font_title.c font_body.c font_small.c
                       INCLUDE_DIRS "."
                       REQUIRES lvgl bt nvs_flash esp_lcd esp_driver_i2c esp_driver_gpio esp_timer)
