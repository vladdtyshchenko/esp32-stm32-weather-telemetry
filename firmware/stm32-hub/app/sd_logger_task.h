#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Task body for sdLoggerTask (called from freertos.c's StartSdLoggerTask).
//
// Milestone 10, step 1: this is a bring-up probe, not the logger yet. Each
// round brings the card up from scratch, reports what came up over UART and
// reads block 0 repeatedly to measure how reliably the bus carries data; the
// rounds repeat so a card can be ejected and reinserted without resetting the
// board. The mount, LOG_NNNN.CSV and the per-LOG_INTERVAL row (docs/spec.md
// §3.6) replace all of it in the following steps.
void app_sd_logger_task(void);

#ifdef __cplusplus
}
#endif
