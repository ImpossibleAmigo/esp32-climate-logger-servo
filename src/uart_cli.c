#include "uart_cli.h"
#include "app_config.h"
#include "servo_ctrl.h"
#include "storage_fs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "uart_cli"
#define CLI_UART_PORT       UART_NUM_0
#define CLI_RX_BUF_SIZE     1024
#define CLI_LINE_MAX_LEN    96

static uart_cli_get_telemetry_cb_t s_telemetry_cb = NULL;

static void print_help(void)
{
    printf(
        "\n=== Climate Logger CLI Commands ===\n"
        "  HELP                         - Show this menu\n"
        "  STATUS                       - Show RTC, sensor, servo, and SPIFFS state\n"
        "  TIME [YYYY-MM-DD HH:MM:SS]   - Read or set internal RTC time\n"
        "  AUTO                         - Enable automatic temperature control\n"
        "  MANUAL <0..180>              - Switch to manual mode and set servo angle\n"
        "  OPEN | CLOSE                 - Manual shortcuts (90 deg / 0 deg)\n"
        "  THRESH <temp_c>              - Set AUTO temperature threshold in Celsius\n"
        "  DUMP                         - Print full CSV log from SPIFFS\n"
        "  CLEAR                        - Wipe CSV log and reset record counter\n"
        "===================================\n\n"
    );
    fflush(stdout);
}

static void format_rtc_now(char *buf, size_t len)
{
    time_t now = 0;
    struct tm tm_now = {0};
    time(&now);
    localtime_r(&now, &tm_now);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", &tm_now);
}

static void handle_status(void)
{
    char ts[24];
    format_rtc_now(ts, sizeof(ts));

    bme280_data_t data = {0};
    bool has_data = (s_telemetry_cb != NULL) && s_telemetry_cb(&data);

    storage_stats_t stats = {0};
    bool has_stats = (storage_fs_get_stats(&stats) == ESP_OK);

    printf("\n--- SYSTEM STATUS ---\n");
    printf("RTC Time : %s\n", ts);
    if (has_data) {
        printf("BME280   : T=%.2f C | H=%.2f %% | P=%.2f hPa\n",
               data.temperature_c, data.humidity_pct, data.pressure_hpa);
    } else {
        printf("BME280   : waiting for first sample...\n");
    }
    printf("Control  : mode=%s | threshold=%.2f C (hyst=%.1f C) | servo=%u deg\n",
           (servo_ctrl_get_mode() == SERVO_MODE_AUTO) ? "AUTO" : "MANUAL",
           servo_ctrl_get_threshold(),
           APP_TEMP_HYSTERESIS_C,
           servo_ctrl_get_angle());
    if (has_stats) {
        printf("SPIFFS   : records=%lu | used=%zu / %zu B\n",
               (unsigned long)stats.record_count, stats.used_bytes, stats.total_bytes);
    }
    printf("---------------------\n\n");
    fflush(stdout);
}

static void handle_time(const char *args)
{
    if (args == NULL || *args == '\0') {
        char ts[24];
        format_rtc_now(ts, sizeof(ts));
        printf("RTC Time: %s\n", ts);
        fflush(stdout);
        return;
    }

    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (sscanf(args, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6 ||
        y < 2020 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 ||
        h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) {
        printf("Invalid format. Use: TIME YYYY-MM-DD HH:MM:SS\n");
        fflush(stdout);
        return;
    }

    struct tm tm_new = {0};
    tm_new.tm_year = y - 1900;
    tm_new.tm_mon = mo - 1;
    tm_new.tm_mday = d;
    tm_new.tm_hour = h;
    tm_new.tm_min = mi;
    tm_new.tm_sec = s;
    tm_new.tm_isdst = 0;

    time_t epoch = mktime(&tm_new);
    if (epoch == (time_t)-1) {
        printf("Failed to convert date/time.\n");
        fflush(stdout);
        return;
    }

    struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
    settimeofday(&tv, NULL);

    char ts[24];
    format_rtc_now(ts, sizeof(ts));
    printf("RTC updated to: %s\n", ts);
    fflush(stdout);
}

static void process_command(char *line)
{
    /* Trim leading spaces */
    while (*line == ' ' || *line == '\t') {
        line++;
    }

    /* Trim trailing whitespace */
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t' ||
                       line[len - 1] == '\r' || line[len - 1] == '\n')) {
        line[--len] = '\0';
    }
    if (len == 0) {
        return;
    }

    /* Extract uppercase command token */
    char cmd[16] = {0};
    size_t i = 0;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && i < sizeof(cmd) - 1) {
        cmd[i] = (char)toupper((unsigned char)line[i]);
        i++;
    }
    cmd[i] = '\0';

    const char *args = &line[i];
    while (*args == ' ' || *args == '\t') {
        args++;
    }

    if (strcmp(cmd, "HELP") == 0) {
        print_help();
    } else if (strcmp(cmd, "STATUS") == 0) {
        handle_status();
    } else if (strcmp(cmd, "TIME") == 0) {
        handle_time(args);
    } else if (strcmp(cmd, "AUTO") == 0) {
        servo_ctrl_set_mode(SERVO_MODE_AUTO);
        printf("Mode set to AUTO (threshold=%.2f C)\n", servo_ctrl_get_threshold());
    } else if (strcmp(cmd, "OPEN") == 0) {
        servo_ctrl_set_mode(SERVO_MODE_MANUAL);
        servo_ctrl_set_angle(APP_SERVO_ANGLE_OPEN);
        printf("Mode=MANUAL | Servo OPEN (%d deg)\n", APP_SERVO_ANGLE_OPEN);
    } else if (strcmp(cmd, "CLOSE") == 0) {
        servo_ctrl_set_mode(SERVO_MODE_MANUAL);
        servo_ctrl_set_angle(APP_SERVO_ANGLE_CLOSED);
        printf("Mode=MANUAL | Servo CLOSED (%d deg)\n", APP_SERVO_ANGLE_CLOSED);
    } else if (strcmp(cmd, "MANUAL") == 0 || strcmp(cmd, "MAN") == 0) {
        if (*args == '\0') {
            printf("Usage: MANUAL <0..180>\n");
        } else {
            char *endptr = NULL;
            long angle = strtol(args, &endptr, 10);
            if (endptr == args || angle < 0 || angle > 180) {
                printf("Invalid angle. Enter a value from 0 to 180.\n");
            } else {
                servo_ctrl_set_mode(SERVO_MODE_MANUAL);
                servo_ctrl_set_angle((uint8_t)angle);
                printf("Mode=MANUAL | Servo set to %ld deg\n", angle);
            }
        }
    } else if (strcmp(cmd, "THRESH") == 0) {
        if (*args == '\0') {
            printf("Current threshold: %.2f C (usage: THRESH <temp_c>)\n",
                   servo_ctrl_get_threshold());
        } else {
            char *endptr = NULL;
            float thresh = strtof(args, &endptr);
            if (endptr == args || thresh < -40.0f || thresh > 85.0f) {
                printf("Invalid threshold. Enter a temperature between -40.0 and 85.0 C.\n");
            } else {
                servo_ctrl_set_threshold(thresh);
                printf("Threshold updated to %.2f C\n", thresh);
            }
        }
    } else if (strcmp(cmd, "DUMP") == 0) {
        storage_fs_dump_uart();
    } else if (strcmp(cmd, "CLEAR") == 0) {
        if (storage_fs_clear() == ESP_OK) {
            printf("CSV log cleared.\n");
        } else {
            printf("Failed to clear CSV log.\n");
        }
    } else {
        printf("Unknown command: '%s'. Type HELP for available commands.\n", cmd);
    }
    fflush(stdout);
}

static void uart_cli_task(void *arg)
{
    (void)arg;
    char line[CLI_LINE_MAX_LEN];
    size_t pos = 0;
    uint8_t ch = 0;

    print_help();

    while (1) {
        int n = uart_read_bytes(CLI_UART_PORT, &ch, 1, pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            if (pos > 0) {
                line[pos] = '\0';
                process_command(line);
                pos = 0;
            }
        } else if (ch == '\b' || ch == 0x7F) {
            if (pos > 0) {
                pos--;
            }
        } else if (ch >= 32 && ch < 127 && pos < (sizeof(line) - 1)) {
            line[pos++] = (char)ch;
        }
    }
}

esp_err_t uart_cli_start(uart_cli_get_telemetry_cb_t telemetry_cb)
{
    s_telemetry_cb = telemetry_cb;

    if (!uart_is_driver_installed(CLI_UART_PORT)) {
        esp_err_t err = uart_driver_install(CLI_UART_PORT, CLI_RX_BUF_SIZE, 0, 0, NULL, 0);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "UART driver install failed: %s", esp_err_to_name(err));
            return err;
        }
    }

    BaseType_t ok = xTaskCreate(uart_cli_task, "uart_cli_task", 4096, NULL, 4, NULL);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to create uart_cli_task");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "UART CLI started on UART0 (type HELP)");
    return ESP_OK;
}