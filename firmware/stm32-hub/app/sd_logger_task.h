#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Task body for sdLoggerTask (called from freertos.c's StartSdLoggerTask).
//
// Milestone 10, step 3: this is a bring-up probe, not the logger yet. Each
// round mounts the card from scratch, reads block 0 repeatedly as a smoke test
// of the block layer, then writes a short file to prove the whole stack - the
// first time CMD24 runs against real hardware. The rounds repeat so a card can
// be ejected and reinserted without resetting the board. LOG_NNNN.CSV and the
// row per LOG_INTERVAL (docs/spec.md §3.6) replace it in step 4.
void app_sd_logger_task(void);

#ifdef __cplusplus
}
#endif
