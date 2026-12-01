#include "backlight_pwm.h"

#include "brightness_slot.h"
#include "tim.h"

void backlightPwmStart() {
    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
}

void backlightPwmSet(uint8_t percent) {
    if (brightness::validLevel(percent)) {
        // PWM mode 1 holds the output high while CNT < CCR1.
        const uint32_t counts = __HAL_TIM_GET_AUTORELOAD(&htim1) + 1u;
        __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, counts * percent / 100u);
    }
}
