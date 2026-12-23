#pragma once

/* --- I2C Bus (BME280) --- */
#define APP_I2C_PORT                0
#define APP_I2C_SDA_GPIO            8
#define APP_I2C_SCL_GPIO            9
#define APP_I2C_FREQ_HZ             100000
#define APP_BME280_ADDR_PRIMARY     0x76
#define APP_BME280_ADDR_SECONDARY   0x77
#define APP_OLED_I2C_ADDR           0x3C

/* --- Actuator (SG90 Servo PWM) --- */
#define APP_SERVO_GPIO              4
#define APP_SERVO_ANGLE_CLOSED      0
#define APP_SERVO_ANGLE_OPEN        90

/* --- Control Logic Defaults --- */
#define APP_DEFAULT_TEMP_THRESH_C   28.5f
#define APP_TEMP_HYSTERESIS_C       1.0f

/* --- Logger & Storage (SPIFFS) --- */
#define APP_LOG_INTERVAL_MS         5000
#define APP_STORAGE_BASE_PATH       "/spiffs"
#define APP_LOG_FILE_PATH           "/spiffs/log.csv"