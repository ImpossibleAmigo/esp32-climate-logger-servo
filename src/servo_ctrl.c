#include "servo_ctrl.h"
#include "app_config.h"

#include "driver/ledc.h"
#include "esp_log.h"

#define TAG "servo_ctrl"

#define SERVO_LEDC_MODE         LEDC_LOW_SPEED_MODE
#define SERVO_LEDC_TIMER        LEDC_TIMER_0
#define SERVO_LEDC_CHANNEL      LEDC_CHANNEL_0
#define SERVO_LEDC_DUTY_RES     LEDC_TIMER_14_BIT
#define SERVO_LEDC_MAX_DUTY     ((1U << 14) - 1U)
#define SERVO_PWM_FREQ_HZ       50

#define SERVO_MIN_PULSE_US      500U
#define SERVO_MAX_PULSE_US      2400U
#define SERVO_PERIOD_US         20000U

static uint8_t s_current_angle = APP_SERVO_ANGLE_CLOSED;
static servo_mode_t s_mode = SERVO_MODE_AUTO;
static float s_temp_threshold_c = APP_DEFAULT_TEMP_THRESH_C;
static bool s_is_open = false;

static uint32_t angle_to_duty(uint8_t angle_deg)
{
    uint32_t pulse_us = SERVO_MIN_PULSE_US +
                        ((uint32_t)angle_deg * (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US)) / 180U;
    return (uint32_t)(((uint64_t)pulse_us * SERVO_LEDC_MAX_DUTY) / SERVO_PERIOD_US);
}

esp_err_t servo_ctrl_init(void)
{
    const ledc_timer_config_t timer_cfg = {
        .speed_mode = SERVO_LEDC_MODE,
        .duty_resolution = SERVO_LEDC_DUTY_RES,
        .timer_num = SERVO_LEDC_TIMER,
        .freq_hz = SERVO_PWM_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        return err;
    }

    const ledc_channel_config_t ch_cfg = {
        .gpio_num = APP_SERVO_GPIO,
        .speed_mode = SERVO_LEDC_MODE,
        .channel = SERVO_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = SERVO_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    err = ledc_channel_config(&ch_cfg);
    if (err != ESP_OK) {
        return err;
    }

    s_mode = SERVO_MODE_AUTO;
    s_temp_threshold_c = APP_DEFAULT_TEMP_THRESH_C;
    s_is_open = false;

    err = servo_ctrl_set_angle(APP_SERVO_ANGLE_CLOSED);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SG90 initialized on GPIO %d (thresh=%.1f C, hyst=%.1f C)",
                 APP_SERVO_GPIO, s_temp_threshold_c, APP_TEMP_HYSTERESIS_C);
    }
    return err;
}

esp_err_t servo_ctrl_set_angle(uint8_t angle_deg)
{
    if (angle_deg > 180) {
        angle_deg = 180;
    }

    uint32_t duty = angle_to_duty(angle_deg);
    esp_err_t err = ledc_set_duty(SERVO_LEDC_MODE, SERVO_LEDC_CHANNEL, duty);
    if (err != ESP_OK) {
        return err;
    }

    err = ledc_update_duty(SERVO_LEDC_MODE, SERVO_LEDC_CHANNEL);
    if (err == ESP_OK) {
        s_current_angle = angle_deg;
        s_is_open = (angle_deg >= (APP_SERVO_ANGLE_OPEN / 2));
    }
    return err;
}

uint8_t servo_ctrl_get_angle(void)
{
    return s_current_angle;
}

void servo_ctrl_set_mode(servo_mode_t mode)
{
    s_mode = mode;
    ESP_LOGI(TAG, "Control mode set to %s", (mode == SERVO_MODE_AUTO) ? "AUTO" : "MANUAL");
}

servo_mode_t servo_ctrl_get_mode(void)
{
    return s_mode;
}

void servo_ctrl_set_threshold(float temp_c)
{
    s_temp_threshold_c = temp_c;
    ESP_LOGI(TAG, "Temperature threshold updated to %.2f C", s_temp_threshold_c);
}

float servo_ctrl_get_threshold(void)
{
    return s_temp_threshold_c;
}

void servo_ctrl_update_auto(float current_temp_c)
{
    if (s_mode != SERVO_MODE_AUTO) {
        return;
    }

    if (!s_is_open && current_temp_c >= s_temp_threshold_c) {
        servo_ctrl_set_angle(APP_SERVO_ANGLE_OPEN);
        ESP_LOGI(TAG, "AUTO trigger: T=%.2f C >= %.2f C -> Servo OPEN (%d deg)",
                 current_temp_c, s_temp_threshold_c, APP_SERVO_ANGLE_OPEN);
    } else if (s_is_open && current_temp_c <= (s_temp_threshold_c - APP_TEMP_HYSTERESIS_C)) {
        servo_ctrl_set_angle(APP_SERVO_ANGLE_CLOSED);
        ESP_LOGI(TAG, "AUTO release: T=%.2f C <= %.2f C -> Servo CLOSED (%d deg)",
                 current_temp_c, s_temp_threshold_c - APP_TEMP_HYSTERESIS_C, APP_SERVO_ANGLE_CLOSED);
    }
}
