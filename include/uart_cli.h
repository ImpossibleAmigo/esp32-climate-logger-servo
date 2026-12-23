#pragma once

#include <stdbool.h>
#include "bme280_i2c.h"
#include "esp_err.h"

typedef bool (*uart_cli_get_telemetry_cb_t)(bme280_data_t *out_data);

/**
 * @brief Start the interactive UART0 CLI FreeRTOS task.
 *
 * @param telemetry_cb Thread-safe callback returning latest sensor snapshot for STATUS.
 */
esp_err_t uart_cli_start(uart_cli_get_telemetry_cb_t telemetry_cb);