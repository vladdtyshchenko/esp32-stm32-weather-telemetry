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

#include <cstdint>

// What the service line of docs/spec.md §4 reports for the card. Three values
// rather than the OK/ERR pair §4 names, because the first LOG_INTERVAL after
// boot is neither: nothing has been attempted yet, so "error" would be a
// slander and "ok" a claim about a card no one has touched.
//
// Declared outside the extern "C" block above because freertos.c includes this
// header and has no use for any of it - the same split sd_disk.h makes for
// sd_disk_card().
enum class SdStatus : uint8_t { kInit, kOk, kError };

// Written by sdLoggerTask, read by displayTask, deliberately without a mutex.
// The telemetry snapshot needs one because it is several fields that have to
// agree with each other: a fresh packet beside a stale tick would misreport the
// age. This has nothing to agree with - one value, one writer, one reader - and
// an aligned load or store of it cannot tear on this core, so a lock would only
// add two places to block.
SdStatus app_sd_logger_status();
#endif
