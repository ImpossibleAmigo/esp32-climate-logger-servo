#pragma once

#include <stdint.h>
#include "esp_err.h"

#define OLED_WIDTH   128
#define OLED_HEIGHT  64
#define OLED_PAGES   (OLED_HEIGHT / 8)

/**
 * @brief Initialize SSD1306 128x64 display over the already-configured I2C bus.
 */
esp_err_t oled_ssd1306_init(void);

/**
 * @brief Clear internal framebuffer (does not send to display until flush).
 */
void oled_ssd1306_clear(void);

/**
 * @brief Draw an ASCII text line at the given page (0..7) and x pixel offset (0..127).
 */
void oled_ssd1306_draw_text(uint8_t page, uint8_t x, const char *text);

/**
 * @brief Push the entire framebuffer to SSD1306 over I2C.
 */
esp_err_t oled_ssd1306_flush(void);