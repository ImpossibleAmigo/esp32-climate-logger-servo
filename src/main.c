#include "app_config.h"
#include "bme280_i2c.h"
#include "oled_ssd1306.h"
#include "servo_ctrl.h"

#include <stdio.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "main"

static void update_oled(const bme280_data_t *data)
{
    char line[24];
    oled_ssd1306_clear();
    oled_ssd1306_draw_text(0, 0, "CLIMATE LOGGER");
    oled_ssd1306_draw_text(1, 0, "---------------------");

    snprintf(line, sizeof(line), "T: %.2f C", data->temperature_c);
    oled_ssd1306_draw_text(2, 0, line);

    snprintf(line, sizeof(line), "H: %.1f %%", data->humidity_pct);
    oled_ssd1306_draw_text(3, 0, line);

    snprintf(line, sizeof(line), "P: %.1f HPA", data->pressure_hpa);
    oled_ssd1306_draw_text(4, 0, line);

    snprintf(line, sizeof(line), "MODE: %s",
             (servo_ctrl_get_mode() == SERVO_MODE_AUTO) ? "AUTO" : "MAN");
    oled_ssd1306_draw_text(6, 0, line);

    snprintf(line, sizeof(line), "SERVO: %u DEG", servo_ctrl_get_angle());
    oled_ssd1306_draw_text(7, 0, line);

    oled_ssd1306_flush();
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== Step 3.5: BME280 + SG90 + SSD1306 Bring-up ===");

    if (bme280_i2c_init() != ESP_OK) {
        ESP_LOGE(TAG, "BME280 init failed");
        return;
    }

    bool oled_ok = (oled_ssd1306_init() == ESP_OK);

    if (servo_ctrl_init() != ESP_OK) {
        ESP_LOGE(TAG, "Servo init failed");
        return;
    }

    bme280_data_t data = {0};
    while (1) {
        if (bme280_i2c_read(&data) == ESP_OK) {
            servo_ctrl_update_auto(data.temperature_c);
            ESP_LOGI(TAG, "T=%.2f C | H=%.2f %% | P=%.2f hPa | Servo=%u deg",
                     data.temperature_c, data.humidity_pct, data.pressure_hpa,
                     servo_ctrl_get_angle());
            if (oled_ok) {
                update_oled(&data);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}