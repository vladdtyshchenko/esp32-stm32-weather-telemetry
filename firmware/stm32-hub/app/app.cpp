#include "app.h"

#include "logger_task.h"
#include "main.h"
#include "radio_rx_task.h"
#include "backlight_pwm.h"
#include "startup_brightness.h"

#include "cmsis_os2.h"
#include "FreeRTOS.h"
#include "task.h"

extern "C" osThreadId_t displayTaskHandle;

namespace {

constexpr uint32_t kBrightnessSelected = 1u;
brightness::StartupBrightness startup;

}  // namespace

void app_startup_brightness_begin(uint32_t start) {
    startup = brightness::StartupBrightness(start);
}

void app_startup_brightness_publish(std::optional<uint8_t> level) {
    taskENTER_CRITICAL();
    startup.publish(level, HAL_GetTick());
    taskEXIT_CRITICAL();
}

void app_startup_brightness_resolve() {
    for (;;) {
        taskENTER_CRITICAL();
        const auto selected = startup.resolve(HAL_GetTick());
        taskEXIT_CRITICAL();
        if (selected) {
            osThreadFlagsSet(displayTaskHandle, kBrightnessSelected);
            return;
        }
        osDelay(1);
    }
}

uint8_t app_startup_brightness_wait() {
    osThreadFlagsWait(kBrightnessSelected, osFlagsWaitAny, osWaitForever);
    taskENTER_CRITICAL();
    const uint8_t level = *startup.resolve(HAL_GetTick());
    taskEXIT_CRITICAL();
    return level;
}

void app_init(void) {
    // CubeMX enables EXTI9_5 inside MX_GPIO_Init(), i.e. at the very top of
    // main(), long before radioIrqSemHandle exists. The generator offers no
    // switch to separate the vector from the enable, so the policy - an
    // interrupt source goes live where its consumer is ready - is restored
    // here explicitly and re-applied in StartRadioRxTask().
    app_radio_rx_disable_irq();
    backlightPwmStart();
    app_radio_rx_init();
}

extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    app_radio_rx_handle_exti(GPIO_Pin);
    // future EXTI-driven peripherals dispatch here too, e.g.:
    // sd_card_task_handle_exti(GPIO_Pin);
}

void app_handle_stack_overflow(const char* taskName) {
    app_log_direct("STACK OVERFLOW: ");
    app_log_direct(taskName);
    app_log_direct("\r\n");
    __disable_irq();
    while (true) {}
}
