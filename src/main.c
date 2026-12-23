#include "bme280_i2c.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "main"

void app_main(void)
{
    ESP_LOGI(TAG, "=== Step 2: BME280 I2C Bring-up ===");

    esp_err_t err = bme280_i2c_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BME280 init failed: %s", esp_err_to_name(err));
        return;
    }

    bme280_data_t data = {0};
    while (1) {
        if (bme280_i2c_read(&data) == ESP_OK) {
            ESP_LOGI(TAG, "T=%.2f C | H=%.2f %% | P=%.2f hPa",
                     data.temperature_c, data.humidity_pct, data.pressure_hpa);
        } else {
            ESP_LOGW(TAG, "Failed to read BME280");
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}