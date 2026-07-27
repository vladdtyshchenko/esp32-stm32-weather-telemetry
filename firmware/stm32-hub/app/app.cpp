#include "app.h"

#include "logger_task.h"
#include "main.h"
#include "radio_rx_task.h"
#include "display_task.h"

void app_init(void) {
    // CubeMX enables EXTI9_5 inside MX_GPIO_Init(), i.e. at the very top of
    // main(), long before radioIrqSemHandle exists. The generator offers no
    // switch to separate the vector from the enable, so the policy - an
    // interrupt source goes live where its consumer is ready - is restored
    // here explicitly and re-applied in StartRadioRxTask().
    app_radio_rx_disable_irq();
    // Display first: if app_radio_rx_init() halts below, the panel is already
    // up and showing something rather than random GRAM content. The ~545 ms of
    // display bring-up no longer sits inside the EXTI window - the pair above
    // shrinks it to the few MX_*_Init calls between MX_GPIO_Init() and
    // app_init(). An edge landing in what is left costs nothing: releasing a
    // null radioIrqSemHandle returns osErrorParameter, and the first drain in
    // app_radio_rx_task() picks the packet up anyway.
    app_display_init();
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
