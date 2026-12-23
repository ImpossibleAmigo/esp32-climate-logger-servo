#include "oled_ssd1306.h"
#include "app_config.h"

#include <ctype.h>
#include <string.h>
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#define TAG "oled_ssd1306"
#define OLED_I2C_TIMEOUT_MS 100

static uint8_t s_fb[OLED_PAGES][OLED_WIDTH];
static bool s_ready = false;

static esp_err_t oled_send_cmd(uint8_t cmd)
{
    uint8_t pkt[2] = { 0x00, cmd };
    return i2c_master_write_to_device(
        APP_I2C_PORT,
        APP_OLED_I2C_ADDR,
        pkt,
        sizeof(pkt),
        pdMS_TO_TICKS(OLED_I2C_TIMEOUT_MS)
    );
}

static void get_glyph_5x7(char c, uint8_t cols[5])
{
    uint8_t u = (uint8_t)toupper((unsigned char)c);
    uint8_t g[5] = { 0, 0, 0, 0, 0 };

    switch (u) {
        case '0': g[0]=0b00111110; g[1]=0b01000001; g[2]=0b01001001; g[3]=0b01000001; g[4]=0b00111110; break;
        case '1': g[0]=0b00000000; g[1]=0b01000010; g[2]=0b01111111; g[3]=0b01000000; g[4]=0b00000000; break;
        case '2': g[0]=0b01100010; g[1]=0b01010001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b01000110; break;
        case '3': g[0]=0b00100010; g[1]=0b01000001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110110; break;
        case '4': g[0]=0b00011000; g[1]=0b00010100; g[2]=0b00010010; g[3]=0b01111111; g[4]=0b00010000; break;
        case '5': g[0]=0b00101111; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110001; break;
        case '6': g[0]=0b00111110; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110010; break;
        case '7': g[0]=0b00000001; g[1]=0b01110001; g[2]=0b00001001; g[3]=0b00000101; g[4]=0b00000011; break;
        case '8': g[0]=0b00110110; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110110; break;
        case '9': g[0]=0b00100110; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00111110; break;

        case 'A': g[0]=0b01111100; g[1]=0b00010010; g[2]=0b00010001; g[3]=0b00010010; g[4]=0b01111100; break;
        case 'B': g[0]=0b01111111; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110110; break;
        case 'C': g[0]=0b00111110; g[1]=0b01000001; g[2]=0b01000001; g[3]=0b01000001; g[4]=0b00100010; break;
        case 'D': g[0]=0b01111111; g[1]=0b01000001; g[2]=0b01000001; g[3]=0b00100010; g[4]=0b00011100; break;
        case 'E': g[0]=0b01111111; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b01000001; break;
        case 'F': g[0]=0b01111111; g[1]=0b00001001; g[2]=0b00001001; g[3]=0b00001001; g[4]=0b00000001; break;
        case 'G': g[0]=0b00111110; g[1]=0b01000001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b01111010; break;
        case 'H': g[0]=0b01111111; g[1]=0b00001000; g[2]=0b00001000; g[3]=0b00001000; g[4]=0b01111111; break;
        case 'I': g[0]=0b00000000; g[1]=0b01000001; g[2]=0b01111111; g[3]=0b01000001; g[4]=0b00000000; break;
        case 'J': g[0]=0b00100000; g[1]=0b01000000; g[2]=0b01000001; g[3]=0b00111111; g[4]=0b00000001; break;
        case 'K': g[0]=0b01111111; g[1]=0b00001000; g[2]=0b00010100; g[3]=0b00100010; g[4]=0b01000001; break;
        case 'L': g[0]=0b01111111; g[1]=0b01000000; g[2]=0b01000000; g[3]=0b01000000; g[4]=0b01000000; break;
        case 'M': g[0]=0b01111111; g[1]=0b00000010; g[2]=0b00001100; g[3]=0b00000010; g[4]=0b01111111; break;
        case 'N': g[0]=0b01111111; g[1]=0b00000100; g[2]=0b00001000; g[3]=0b00010000; g[4]=0b01111111; break;
        case 'O': g[0]=0b00111110; g[1]=0b01000001; g[2]=0b01000001; g[3]=0b01000001; g[4]=0b00111110; break;
        case 'P': g[0]=0b01111111; g[1]=0b00001001; g[2]=0b00001001; g[3]=0b00001001; g[4]=0b00000110; break;
        case 'Q': g[0]=0b00111110; g[1]=0b01000001; g[2]=0b01010001; g[3]=0b00100001; g[4]=0b01011110; break;
        case 'R': g[0]=0b01111111; g[1]=0b00001001; g[2]=0b00011001; g[3]=0b00101001; g[4]=0b01000110; break;
        case 'S': g[0]=0b00100110; g[1]=0b01001001; g[2]=0b01001001; g[3]=0b01001001; g[4]=0b00110010; break;
        case 'T': g[0]=0b00000001; g[1]=0b00000001; g[2]=0b01111111; g[3]=0b00000001; g[4]=0b00000001; break;
        case 'U': g[0]=0b00111111; g[1]=0b01000000; g[2]=0b01000000; g[3]=0b01000000; g[4]=0b00111111; break;
        case 'V': g[0]=0b00011111; g[1]=0b00100000; g[2]=0b01000000; g[3]=0b00100000; g[4]=0b00011111; break;
        case 'W': g[0]=0b00111111; g[1]=0b01000000; g[2]=0b00111000; g[3]=0b01000000; g[4]=0b00111111; break;
        case 'X': g[0]=0b01100011; g[1]=0b00010100; g[2]=0b00001000; g[3]=0b00010100; g[4]=0b01100011; break;
        case 'Y': g[0]=0b00000111; g[1]=0b00001000; g[2]=0b01110000; g[3]=0b00001000; g[4]=0b00000111; break;
        case 'Z': g[0]=0b01100001; g[1]=0b01010001; g[2]=0b01001001; g[3]=0b01000101; g[4]=0b01000011; break;

        case '.': g[0]=0b00000000; g[1]=0b01100000; g[2]=0b01100000; g[3]=0b00000000; g[4]=0b00000000; break;
        case ':': g[0]=0b00000000; g[1]=0b00110110; g[2]=0b00110110; g[3]=0b00000000; g[4]=0b00000000; break;
        case '-': g[0]=0b00001000; g[1]=0b00001000; g[2]=0b00001000; g[3]=0b00001000; g[4]=0b00001000; break;
        case '%': g[0]=0b00100011; g[1]=0b00010011; g[2]=0b00001000; g[3]=0b01100100; g[4]=0b01100010; break;
        case '/': g[0]=0b01100000; g[1]=0b00011000; g[2]=0b00001000; g[3]=0b00000110; g[4]=0b00000001; break;
        case '=': g[0]=0b00010100; g[1]=0b00010100; g[2]=0b00010100; g[3]=0b00010100; g[4]=0b00010100; break;
        default: break;
    }

    memcpy(cols, g, 5);
}

esp_err_t oled_ssd1306_init(void)
{
    static const uint8_t init_seq[] = {
        0xAE,       /* Display OFF */
        0x20, 0x02, /* Page addressing mode */
        0xB0,       /* Page 0 */
        0xC8,       /* COM output scan direction remapped */
        0x00, 0x10, /* Lower/higher column start = 0 */
        0x40,       /* Display start line = 0 */
        0x81, 0xCF, /* Contrast */
        0xA1,       /* Segment remap */
        0xA6,       /* Normal display (non-inverted) */
        0xA8, 0x3F, /* Multiplex ratio 1/64 */
        0xA4,       /* Output follows RAM content */
        0xD3, 0x00, /* Display offset = 0 */
        0xD5, 0x80, /* Clock divide ratio */
        0xD9, 0xF1, /* Pre-charge period */
        0xDA, 0x12, /* COM pins hardware config (128x64) */
        0xDB, 0x40, /* VCOMH deselect level */
        0x8D, 0x14, /* Enable charge pump */
        0xAF        /* Display ON */
    };

    for (size_t i = 0; i < sizeof(init_seq); i++) {
        esp_err_t err = oled_send_cmd(init_seq[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "SSD1306 not responding at 0x%02X (%s)",
                     APP_OLED_I2C_ADDR, esp_err_to_name(err));
            s_ready = false;
            return err;
        }
    }

    s_ready = true;
    oled_ssd1306_clear();
    oled_ssd1306_flush();
    ESP_LOGI(TAG, "SSD1306 128x64 initialized at 0x%02X", APP_OLED_I2C_ADDR);
    return ESP_OK;
}

void oled_ssd1306_clear(void)
{
    memset(s_fb, 0, sizeof(s_fb));
}

void oled_ssd1306_draw_text(uint8_t page, uint8_t x, const char *text)
{
    if (page >= OLED_PAGES || text == NULL) {
        return;
    }

    while (*text != '\0' && (x + 5) < OLED_WIDTH) {
        uint8_t glyph[5];
        get_glyph_5x7(*text++, glyph);
        for (int i = 0; i < 5; i++) {
            s_fb[page][x + i] = glyph[i];
        }
        s_fb[page][x + 5] = 0x00; /* 1px spacing between characters */
        x += 6;
    }
}

esp_err_t oled_ssd1306_flush(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t line_pkt[OLED_WIDTH + 1];
    line_pkt[0] = 0x40; /* Data control byte */

    for (uint8_t page = 0; page < OLED_PAGES; page++) {
        esp_err_t err = oled_send_cmd((uint8_t)(0xB0 | page));
        if (err != ESP_OK) return err;
        err = oled_send_cmd(0x00);
        if (err != ESP_OK) return err;
        err = oled_send_cmd(0x10);
        if (err != ESP_OK) return err;

        memcpy(&line_pkt[1], s_fb[page], OLED_WIDTH);
        err = i2c_master_write_to_device(
            APP_I2C_PORT,
            APP_OLED_I2C_ADDR,
            line_pkt,
            sizeof(line_pkt),
            pdMS_TO_TICKS(OLED_I2C_TIMEOUT_MS)
        );
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}