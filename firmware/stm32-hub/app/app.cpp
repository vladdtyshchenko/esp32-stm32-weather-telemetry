#include "app.h"

#include <atomic>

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
static_assert(std::atomic<bool>::is_always_lock_free);
std::atomic<bool> startupPending{false};
bool displayWaiting = false;

// Called from TIM2 or with TIM2 masked by the task critical section.
bool selectStartupBrightness(uint32_t now) {
    if (!startup.resolve(now)) {
        return false;
    }
    startupPending.store(false, std::memory_order_relaxed);
    return displayWaiting;
}

}  // namespace

void app_startup_brightness_begin(uint32_t start) {
    startup = brightness::StartupBrightness(start);
    startupPending.store(true, std::memory_order_release);
}

void app_startup_brightness_publish(std::optional<uint8_t> level) {
    taskENTER_CRITICAL();
    const uint32_t now = HAL_GetTick();
    startup.publish(level, now);
    const bool notify = startupPending.load(std::memory_order_relaxed) &&
                        selectStartupBrightness(now);
    taskEXIT_CRITICAL();
    if (notify) {
        osThreadFlagsSet(displayTaskHandle, kBrightnessSelected);
    }
}

void app_startup_brightness_tick(uint32_t now) {
    // Decide on the deadline interrupt before any task can publish later
    // in the same millisecond. The ISR can also run before the scheduler.
    if (startupPending.load(std::memory_order_acquire) && selectStartupBrightness(now)) {
        osThreadFlagsSet(displayTaskHandle, kBrightnessSelected);
    }
}

uint8_t app_startup_brightness_wait() {
    taskENTER_CRITICAL();
    const auto selected = startup.selected();
    displayWaiting = !selected;
    taskEXIT_CRITICAL();
    if (selected) {
        return *selected;
    }

    osThreadFlagsWait(kBrightnessSelected, osFlagsWaitAny, osWaitForever);
    taskENTER_CRITICAL();
    const uint8_t level = *startup.selected();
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
