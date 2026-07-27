#include "telemetry_state.h"

#include "cmsis_os2.h"
#include "logger_task.h"

extern osMutexId_t telemetryStateMutexHandle;

namespace {

// Written only under telemetryStateMutexHandle. Zero-initialised before the
// scheduler starts, so `valid` reads false until the first packet lands.
TelemetrySnapshot state{};

} // namespace

void app_telemetry_publish(const telemetry::TelemetryPacket& packet) {
    if (osMutexAcquire(telemetryStateMutexHandle, osWaitForever) != osOK) {
        app_log("telemetry state: mutex acquire failed\r\n");
        return;   // drop the update rather than write it unprotected
    }
    state.packet = packet;
    state.receivedTick = osKernelGetTickCount();
    state.valid = true;
    osMutexRelease(telemetryStateMutexHandle);
}

void app_telemetry_snapshot(TelemetrySnapshot& out) {
    if (osMutexAcquire(telemetryStateMutexHandle, osWaitForever) != osOK) {
        out.valid = false;   // placeholders beat a possibly torn read
        return;
    }
    out = state;
    osMutexRelease(telemetryStateMutexHandle);
}
