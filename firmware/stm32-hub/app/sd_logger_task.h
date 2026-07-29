#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Task body for sdLoggerTask (called from freertos.c's StartSdLoggerTask).
//
// One iteration of the logger: wait for the next LOG_INTERVAL boundary, mount
// and open the boot's LOG_NNNN.CSV if that is not already done, then append a
// snapshot row and sync it (docs/spec.md §3.6). freertos.c supplies the loop.
//
// Nothing here ever gives up for good. A card that is absent, swapped or
// failing costs one row and one bring-up attempt per interval, and the radio
// and display tasks are untouched by any of it (§5).
void app_sd_logger_task(void);

#ifdef __cplusplus
}
#endif
