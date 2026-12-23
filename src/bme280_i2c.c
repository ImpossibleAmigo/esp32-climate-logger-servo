#include "bme280_i2c.h"
#include "app_config.h"

#include <stdint.h>
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "bme280_i2c"

#define BME280_REG_CHIP_ID      0xD0
#define BME280_REG_RESET        0xE0
#define BME280_REG_CTRL_HUM     0xF2
#define BME280_REG_STATUS       0xF3
#define BME280_REG_CTRL_MEAS    0xF4
#define BME280_REG_CONFIG       0xF5
#define BME280_REG_PRESS_MSB    0xF7
#define BME280_REG_CALIB_00     0x88
#define BME280_REG_CALIB_26     0xE1

#define BME280_CHIP_ID          0x60
#define BMP280_CHIP_ID          0x58
#define BME280_SOFT_RESET_CMD   0xB6
#define BME280_I2C_TIMEOUT_MS   100

typedef struct {
    uint16_t dig_T1;
    int16_t  dig_T2;
    int16_t  dig_T3;
    uint16_t dig_P1;
    int16_t  dig_P2;
    int16_t  dig_P3;
    int16_t  dig_P4;
    int16_t  dig_P5;
    int16_t  dig_P6;
    int16_t  dig_P7;
    int16_t  dig_P8;
    int16_t  dig_P9;
    uint8_t  dig_H1;
    int16_t  dig_H2;
    uint8_t  dig_H3;
    int16_t  dig_H4;
    int16_t  dig_H5;
    int8_t   dig_H6;
} bme280_calib_t;

static uint8_t s_dev_addr = 0;
static bool s_has_humidity = false;
static bme280_calib_t s_calib = {0};

static esp_err_t i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_write_read_device(
        APP_I2C_PORT,
        addr,
        &reg,
        1,
        buf,
        len,
        pdMS_TO_TICKS(BME280_I2C_TIMEOUT_MS)
    );
}

static esp_err_t i2c_write_reg(uint8_t addr, uint8_t reg, uint8_t val)
{
    uint8_t data[2] = { reg, val };
    return i2c_master_write_to_device(
        APP_I2C_PORT,
        addr,
        data,
        sizeof(data),
        pdMS_TO_TICKS(BME280_I2C_TIMEOUT_MS)
    );
}

static esp_err_t read_calibration_data(void)
{
    uint8_t buf[26] = {0};
    esp_err_t err = i2c_read_reg(s_dev_addr, BME280_REG_CALIB_00, buf, sizeof(buf));
    if (err != ESP_OK) {
        return err;
    }

    s_calib.dig_T1 = (uint16_t)((buf[1] << 8) | buf[0]);
    s_calib.dig_T2 = (int16_t)((buf[3] << 8) | buf[2]);
    s_calib.dig_T3 = (int16_t)((buf[5] << 8) | buf[4]);

    s_calib.dig_P1 = (uint16_t)((buf[7] << 8) | buf[6]);
    s_calib.dig_P2 = (int16_t)((buf[9] << 8) | buf[8]);
    s_calib.dig_P3 = (int16_t)((buf[11] << 8) | buf[10]);
    s_calib.dig_P4 = (int16_t)((buf[13] << 8) | buf[12]);
    s_calib.dig_P5 = (int16_t)((buf[15] << 8) | buf[14]);
    s_calib.dig_P6 = (int16_t)((buf[17] << 8) | buf[16]);
    s_calib.dig_P7 = (int16_t)((buf[19] << 8) | buf[18]);
    s_calib.dig_P8 = (int16_t)((buf[21] << 8) | buf[20]);
    s_calib.dig_P9 = (int16_t)((buf[23] << 8) | buf[22]);
    s_calib.dig_H1 = buf[25];

    if (s_has_humidity) {
        uint8_t h_buf[7] = {0};
        err = i2c_read_reg(s_dev_addr, BME280_REG_CALIB_26, h_buf, sizeof(h_buf));
        if (err != ESP_OK) {
            return err;
        }

        s_calib.dig_H2 = (int16_t)((h_buf[1] << 8) | h_buf[0]);
        s_calib.dig_H3 = h_buf[2];

        int16_t h4 = (int16_t)(((uint16_t)h_buf[3] << 4) | (h_buf[4] & 0x0F));
        if (h4 & 0x0800) {
            h4 = (int16_t)(h4 | 0xF000);
        }
        s_calib.dig_H4 = h4;

        int16_t h5 = (int16_t)(((uint16_t)h_buf[5] << 4) | ((h_buf[4] >> 4) & 0x0F));
        if (h5 & 0x0800) {
            h5 = (int16_t)(h5 | 0xF000);
        }
        s_calib.dig_H5 = h5;
        s_calib.dig_H6 = (int8_t)h_buf[6];
    }

    return ESP_OK;
}

esp_err_t bme280_i2c_init(void)
{
    const i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = APP_I2C_SDA_GPIO,
        .scl_io_num = APP_I2C_SCL_GPIO,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = APP_I2C_FREQ_HZ,
        .clk_flags = 0,
    };

    esp_err_t err = i2c_param_config(APP_I2C_PORT, &conf);
    if (err != ESP_OK) {
        return err;
    }

    err = i2c_driver_install(APP_I2C_PORT, conf.mode, 0, 0, 0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    const uint8_t candidates[2] = { APP_BME280_ADDR_PRIMARY, APP_BME280_ADDR_SECONDARY };
    uint8_t chip_id = 0;
    s_dev_addr = 0;

    for (size_t i = 0; i < 2; i++) {
        if (i2c_read_reg(candidates[i], BME280_REG_CHIP_ID, &chip_id, 1) == ESP_OK) {
            if (chip_id == BME280_CHIP_ID || chip_id == BMP280_CHIP_ID) {
                s_dev_addr = candidates[i];
                s_has_humidity = (chip_id == BME280_CHIP_ID);
                break;
            }
        }
    }

    if (s_dev_addr == 0) {
        ESP_LOGE(TAG, "Sensor not found on I2C (SDA=%d, SCL=%d)", APP_I2C_SDA_GPIO, APP_I2C_SCL_GPIO);
        return ESP_ERR_NOT_FOUND;
    }

    if (s_has_humidity) {
        ESP_LOGI(TAG, "BME280 detected at 0x%02X (chip_id=0x%02X)", s_dev_addr, chip_id);
    } else {
        ESP_LOGW(TAG, "BMP280 detected at 0x%02X (chip_id=0x%02X) - humidity unavailable", s_dev_addr, chip_id);
    }

    err = i2c_write_reg(s_dev_addr, BME280_REG_RESET, BME280_SOFT_RESET_CMD);
    if (err != ESP_OK) {
        return err;
    }
    vTaskDelay(pdMS_TO_TICKS(10));

    err = read_calibration_data();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read calibration registers");
        return err;
    }

    /* Order matters per Bosch datasheet: ctrl_hum must be written before ctrl_meas */
    if (s_has_humidity) {
        err = i2c_write_reg(s_dev_addr, BME280_REG_CTRL_HUM, 0x01); /* Humidity oversampling x1 */
        if (err != ESP_OK) {
            return err;
        }
    }

    /* Standby 500 ms (0b100), IIR filter coeff 4 (0b010) */
    err = i2c_write_reg(s_dev_addr, BME280_REG_CONFIG, (0x04 << 5) | (0x02 << 2));
    if (err != ESP_OK) {
        return err;
    }

    /* Temp x1 (0b001), Press x1 (0b001), Normal mode (0b11) */
    err = i2c_write_reg(s_dev_addr, BME280_REG_CTRL_MEAS, (0x01 << 5) | (0x01 << 2) | 0x03);
    if (err != ESP_OK) {
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(50));
    return ESP_OK;
}

esp_err_t bme280_i2c_read(bme280_data_t *out_data)
{
    if (out_data == NULL || s_dev_addr == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t raw[8] = {0};
    esp_err_t err = i2c_read_reg(s_dev_addr, BME280_REG_PRESS_MSB, raw, sizeof(raw));
    if (err != ESP_OK) {
        return err;
    }

    int32_t adc_p = ((int32_t)raw[0] << 12) | ((int32_t)raw[1] << 4) | ((int32_t)raw[2] >> 4);
    int32_t adc_t = ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | ((int32_t)raw[5] >> 4);
    int32_t adc_h = ((int32_t)raw[6] << 8)  | (int32_t)raw[7];

    /* Temperature compensation */
    int32_t var1 = ((((adc_t >> 3) - ((int32_t)s_calib.dig_T1 << 1))) * ((int32_t)s_calib.dig_T2)) >> 11;
    int32_t var2 = (((((adc_t >> 4) - ((int32_t)s_calib.dig_T1)) *
                      ((adc_t >> 4) - ((int32_t)s_calib.dig_T1))) >> 12) *
                    ((int32_t)s_calib.dig_T3)) >> 14;
    int32_t t_fine = var1 + var2;
    out_data->temperature_c = ((t_fine * 5 + 128) >> 8) / 100.0f;

    /* Pressure compensation (64-bit integer) */
    int64_t p_var1 = (int64_t)t_fine - 128000;
    int64_t p_var2 = p_var1 * p_var1 * (int64_t)s_calib.dig_P6;
    p_var2 = p_var2 + ((p_var1 * (int64_t)s_calib.dig_P5) << 17);
    p_var2 = p_var2 + (((int64_t)s_calib.dig_P4) << 35);
    p_var1 = ((p_var1 * p_var1 * (int64_t)s_calib.dig_P3) >> 8) +
             ((p_var1 * (int64_t)s_calib.dig_P2) << 12);
    p_var1 = (((((int64_t)1) << 47) + p_var1) * ((int64_t)s_calib.dig_P1)) >> 33;

    if (p_var1 == 0) {
        out_data->pressure_hpa = 0.0f;
    } else {
        int64_t p = 1048576 - adc_p;
        p = (((p << 31) - p_var2) * 3125) / p_var1;
        p_var1 = (((int64_t)s_calib.dig_P9) * (p >> 13) * (p >> 13)) >> 25;
        p_var2 = (((int64_t)s_calib.dig_P8) * p) >> 19;
        p = ((p + p_var1 + p_var2) >> 8) + (((int64_t)s_calib.dig_P7) << 4);
        out_data->pressure_hpa = (float)p / 25600.0f;
    }

    /* Humidity compensation */
    if (!s_has_humidity) {
        out_data->humidity_pct = 0.0f;
    } else {
        int32_t v_x1 = t_fine - 76800;
        v_x1 = (((((adc_h << 14) - (((int32_t)s_calib.dig_H4) << 20) -
                   (((int32_t)s_calib.dig_H5) * v_x1)) + 16384) >> 15) *
                (((((((v_x1 * ((int32_t)s_calib.dig_H6)) >> 10) *
                     (((v_x1 * ((int32_t)s_calib.dig_H3)) >> 11) + 32768)) >> 10) +
                   2097152) * ((int32_t)s_calib.dig_H2) + 8192) >> 14));
        v_x1 = v_x1 - (((((v_x1 >> 15) * (v_x1 >> 15)) >> 7) * ((int32_t)s_calib.dig_H1)) >> 4);
        if (v_x1 < 0) {
            v_x1 = 0;
        }
        if (v_x1 > 419430400) {
            v_x1 = 419430400;
        }
        out_data->humidity_pct = (float)(v_x1 >> 12) / 1024.0f;
    }

    return ESP_OK;
}

bool bme280_i2c_has_humidity(void)
{
    return s_has_humidity;
}