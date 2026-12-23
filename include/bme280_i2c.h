#pragma once

#include <stdbool.h>
#include "esp_err.h"

typedef struct {
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
} bme280_data_t;

/**
 * @brief Initialize I2C master bus, probe BME280 (0x76/0x77), and load calibration data.
 */
esp_err_t bme280_i2c_init(void);

/**
 * @brief Read and compensate temperature, humidity, and pressure from BME280.
 */
esp_err_t bme280_i2c_read(bme280_data_t *out_data);

/**
 * @brief Returns true if detected chip is BME280 (with humidity), false if BMP280.
 */
bool bme280_i2c_has_humidity(void);