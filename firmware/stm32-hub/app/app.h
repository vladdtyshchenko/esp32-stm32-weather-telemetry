#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void app_init(void);

// Called from vApplicationStackOverflowHook() (freertos.c) - not owned by
// any one task, this is a system-wide fault handler, so it lives here
// alongside HAL_GPIO_EXTI_Callback rather than in a specific task file.
void app_handle_stack_overflow(const char* taskName);

#ifdef __cplusplus
}
#endif
