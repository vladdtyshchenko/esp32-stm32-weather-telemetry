#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void app_sd_logger_task(void);
void app_telemetry_capture_task(void);

#ifdef __cplusplus
}

#include <cstdint>

enum class SdStatus : uint8_t { kInit, kOk, kError };

SdStatus app_sd_logger_status();
void app_sd_logger_request_brightness(uint8_t level);
#endif
