#include "telemetry_state.h"

#include "cmsis_os2.h"
#include "logger_task.h"

extern osMutexId_t telemetryStateMutexHandle;

namespace {

// Written only under telemetryStateMutexHandle. Zero-initialised before the
// scheduler starts, so `valid` reads false until the first packet lands.
TelemetrySnapshot state{};

} // namespace

void app_telemetry_publish(const telemetry::TelemetryPacket& packet, uint16_t lost) {
    // Read the clock before taking the lock, so the critical section holds
    // nothing but the three assignments.
    const uint32_t tick = osKernelGetTickCount();

    if (osMutexAcquire(telemetryStateMutexHandle, osWaitForever) != osOK) {
        app_log("telemetry state: publish mutex acquire failed\r\n");
        return;   // drop the update rather than write it unprotected
    }
    state.packet = packet;
    state.receivedTick = tick;
    state.valid = true;
    state.receivedCount++;
    state.lossCount += lost;
    osMutexRelease(telemetryStateMutexHandle);
}

void app_telemetry_snapshot(TelemetrySnapshot& out) {
    if (osMutexAcquire(telemetryStateMutexHandle, osWaitForever) != osOK) {
        app_log("telemetry state: snapshot mutex acquire failed\r\n");
        out = TelemetrySnapshot{};   // defined and empty beats a torn read
        return;
    }
    out = state;
    osMutexRelease(telemetryStateMutexHandle);
}
