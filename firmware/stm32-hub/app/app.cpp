#include "app.h"

#include "radio_rx_task.h"

void app_init(void) {
    radio_rx_task_init();
}

extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    radio_rx_task_handle_exti(GPIO_Pin);
    // future EXTI-driven peripherals dispatch here too, e.g.:
    // sd_card_task_handle_exti(GPIO_Pin);
}
