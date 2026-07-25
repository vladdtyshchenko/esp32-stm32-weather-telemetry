#include "heartbeat_task.h"

#include <cstdio>

#include "cmsis_os2.h"
#include "logger_task.h"

namespace {

constexpr uint32_t kHeartbeatIntervalMs = 5000;

} // namespace

void app_heartbeat_task(void) {
    char line[16];
    snprintf(line, sizeof(line), "heartbeat tick\n");
    app_log(line);
    osDelay(kHeartbeatIntervalMs);
}
