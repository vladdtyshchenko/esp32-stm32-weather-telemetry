#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Creates the panel, draws the static frame and the placeholder values that
// stand in until the first packet arrives. Called from
// app_init(), before osKernelStart() - the ~510 ms of datasheet waits in
// St7735Display::init() run on HAL_Delay, with no scheduler to starve.
void app_display_init(void);

// Task body for displayTask (called from freertos.c's StartDisplayTask).
void app_display_task(void);

#ifdef __cplusplus
}
#endif
