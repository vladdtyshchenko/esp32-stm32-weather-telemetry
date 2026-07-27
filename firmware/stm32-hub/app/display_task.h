#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Creates the panel and draws the milestone-7 test screen. Called from
// app_init(), before osKernelStart() - the ~390 ms of datasheet waits in
// St7735Display::init() run on HAL_Delay, with no scheduler to starve.
void app_display_init(void);

// Task body for displayTask (called from freertos.c's StartDisplayTask).
void app_display_task(void);

#ifdef __cplusplus
}
#endif
