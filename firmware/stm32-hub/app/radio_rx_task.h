#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Configures/verifies the NRF24 radio. Called once from app_init(),
// before osKernelStart() - halts on failure (no scheduler yet to recover).
void radio_rx_task_init(void);

// Task body for radioRxTask (called from freertos.c's StartRadioRxTask).
void app_radio_rx_task(void);

// Radio-specific share of HAL_GPIO_EXTI_Callback (dispatched from app.cpp,
// the single place that function is allowed to exist).
void radio_rx_task_handle_exti(uint16_t GPIO_Pin);

#ifdef __cplusplus
}
#endif
