#include "app_config.h"
#include "bme280_i2c.h"
#include "oled_ssd1306.h"
#include "servo_ctrl.h"
#include "storage_fs.h"
#include "uart_cli.h"

#include <stdio.h>
#include <time.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define TAG "main"

static SemaphoreHandle_t s_telemetry_mutex = NULL;
static bme280_data_t s_latest_data = {0};
static bool s_has_valid_data = false;
static bool s_oled_ok = false;

static bool get_latest_telemetry(bme280_data_t *out_data)
{
    if (out_data == NULL || s_telemetry_mutex == NULL) {
        return false;
    }

    bool valid = false;
    if (xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        if (s_has_valid_data) {
            *out_data = s_latest_data;
            valid = true;
        }
        xSemaphoreGive(s_telemetry_mutex);
    }
    return valid;
}

static void update_oled(const bme280_data_t *data, uint32_t log_count)
{
    char line[32];
    char clock_str[12];

    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);
    strftime(clock_str, sizeof(clock_str), "%H:%M:%S", &tm_now);

    oled_ssd1306_clear();

    snprintf(line, sizeof(line), "LOG  %s", clock_str);
    oled_ssd1306_draw_text(0, 0, line);
    oled_ssd1306_draw_text(1, 0, "---------------------");

    snprintf(line, sizeof(line), "T: %.2f C", data->temperature_c);
    oled_ssd1306_draw_text(2, 0, line);

    snprintf(line, sizeof(line), "H: %.1f %%", data->humidity_pct);
    oled_ssd1306_draw_text(3, 0, line);

    snprintf(line, sizeof(line), "P: %.1f HPA", data->pressure_hpa);
    oled_ssd1306_draw_text(4, 0, line);

    snprintf(line, sizeof(line), "LOGS: %lu", (unsigned long)log_count);
    oled_ssd1306_draw_text(5, 0, line);

    snprintf(line, sizeof(line), "M:%s TH:%.1f",
             (servo_ctrl_get_mode() == SERVO_MODE_AUTO) ? "AUTO" : "MAN",
             servo_ctrl_get_threshold());
    oled_ssd1306_draw_text(6, 0, line);

    snprintf(line, sizeof(line), "SERVO: %u DEG", servo_ctrl_get_angle());
    oled_ssd1306_draw_text(7, 0, line);

    oled_ssd1306_flush();
}

static void telemetry_logger_task(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();
    bme280_data_t data = {0};
    storage_stats_t stats = {0};

    while (1) {
        if (bme280_i2c_read(&data) == ESP_OK) {
            if (xSemaphoreTake(s_telemetry_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
                s_latest_data = data;
                s_has_valid_data = true;
                xSemaphoreGive(s_telemetry_mutex);
            }

            servo_ctrl_update_auto(data.temperature_c);

            log_record_t rec = {
                .temperature_c = data.temperature_c,
                .humidity_pct = data.humidity_pct,
                .pressure_hpa = data.pressure_hpa,
                .servo_angle_deg = servo_ctrl_get_angle(),
                .is_auto_mode = (servo_ctrl_get_mode() == SERVO_MODE_AUTO),
            };

            if (storage_fs_append(&rec) == ESP_OK) {
                storage_fs_get_stats(&stats);
            }

            ESP_LOGI(TAG, "[#%lu] T=%.2f C | H=%.2f %% | P=%.2f hPa | %s | Servo=%u deg",
                     (unsigned long)stats.record_count,
                     data.temperature_c, data.humidity_pct, data.pressure_hpa,
                     rec.is_auto_mode ? "AUTO" : "MAN",
                     rec.servo_angle_deg);

            if (s_oled_ok) {
                update_oled(&data, stats.record_count);
            }
        } else {
            ESP_LOGW(TAG, "BME280 read failed");
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_LOG_INTERVAL_MS));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP32-S3 Climate Logger & Servo Control ===");

    s_telemetry_mutex = xSemaphoreCreateMutex();
    if (s_telemetry_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create telemetry mutex");
        return;
    }

    if (bme280_i2c_init() != ESP_OK) {
        ESP_LOGE(TAG, "BME280 init failed");
        return;
    }

    s_oled_ok = (oled_ssd1306_init() == ESP_OK);

    if (servo_ctrl_init() != ESP_OK) {
        ESP_LOGE(TAG, "Servo init failed");
        return;
    }

    if (storage_fs_init() != ESP_OK) {
        ESP_LOGE(TAG, "Storage init failed");
        return;
    }

    if (uart_cli_start(get_latest_telemetry) != ESP_OK) {
        ESP_LOGE(TAG, "UART CLI init failed");
        return;
    }

    BaseType_t ok = xTaskCreate(telemetry_logger_task, "logger_task", 4096, NULL, 5, NULL);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to create logger_task");
    }
}