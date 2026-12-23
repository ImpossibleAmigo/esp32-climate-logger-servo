#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    SERVO_MODE_AUTO = 0,
    SERVO_MODE_MANUAL = 1,
} servo_mode_t;

esp_err_t servo_ctrl_init(void);
esp_err_t servo_ctrl_set_angle(uint8_t angle_deg);
uint8_t servo_ctrl_get_angle(void);
void servo_ctrl_set_mode(servo_mode_t mode);
servo_mode_t servo_ctrl_get_mode(void);
void servo_ctrl_set_threshold(float temp_c);
float servo_ctrl_get_threshold(void);
void servo_ctrl_update_auto(float current_temp_c);
