#include "heartbeat_task.h"

#include "cmsis_os2.h"
#include "logger_task.h"

namespace {

constexpr uint32_t kHeartbeatIntervalMs = 5000;

} // namespace

void app_heartbeat_task(void) {
    app_log("heartbeat tick\n");
    osDelay(kHeartbeatIntervalMs);
}
