#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Task body for heartbeatTask (called from freertos.c's StartHeartbeatTask).
// Exists to prove real multitasking (milestone 6) - periodic, low-priority,
// independent of radioRxTask.
void app_heartbeat_task(void);

#ifdef __cplusplus
}
#endif
