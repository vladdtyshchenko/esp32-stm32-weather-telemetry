#pragma once

#include <cstdint>

#include "telemetry_packet.h"

// The hub's "latest known reading", shared between radioRxTask (producer) and
// displayTask (consumer; sdLoggerTask joins as a second consumer in milestone
// 10). Unlike the other app/ headers this one is not wrapped in extern "C":
// it carries a C++ type and has no caller in freertos.c to accommodate.
struct TelemetrySnapshot {
    telemetry::TelemetryPacket packet;
    // Kernel tick at the moment the packet was accepted. Unused until
    // milestone 9's age/STALE logic, but stored now so the struct that crosses
    // the task boundary does not have to change then.
    uint32_t receivedTick;
    // False until the first valid packet arrives, so the UI can show
    // placeholders instead of presenting a zeroed packet as a reading.
    bool valid;
};

// Publishes a freshly received packet. radioRxTask is the only producer.
void app_telemetry_publish(const telemetry::TelemetryPacket& packet);

// Copies the latest state out, so the caller renders from its own copy at its
// own pace. `out` is always left fully defined: if the mutex cannot be taken
// it is zeroed, which reads as valid == false, so a caller that trusts the
// flag can never render indeterminate fields.
// Both functions hold the mutex for the assignments alone - no blocking call
// may ever run inside that critical section, which is precisely what makes an
// unbounded osMutexAcquire safe here, unlike the wait on the radio IRQ
// semaphore.
void app_telemetry_snapshot(TelemetrySnapshot& out);
