#include "app.h"

#include "logger_task.h"
#include "main.h"
#include "radio_rx_task.h"
#include "display_task.h"

void app_init(void) {
    // Display first: its ~590 ms of datasheet-mandated waits must not sit
    // between the radio going live (CE high) and the scheduler creating
    // radioIrqSemHandle. See the drain in app_radio_rx_task() for why a
    // packet landing in that window used to be unrecoverable.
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
