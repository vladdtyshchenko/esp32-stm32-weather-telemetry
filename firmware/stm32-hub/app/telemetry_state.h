#pragma once

#include <cstdint>

#include "telemetry_packet.h"

// Age threshold (docs/spec.md §3.4: 3 x SENSOR_INTERVAL) past which the hub
// considers the link stale. In tick units so it compares directly against
// receivedTick below (configTICK_RATE_HZ = 1000, so ticks are milliseconds).
// Lives here rather than per-file (contrast kIrqTimeoutMs in
// radio_rx_task.cpp) because it has two real consumers across milestones:
// displayTask now, sdLoggerTask's age_s in milestone 10 — one definition,
// not two copies that can drift apart.
constexpr uint32_t kStaleThresholdMs = 6000;

// The hub's "latest known reading", shared between radioRxTask (producer) and
// displayTask (consumer; sdLoggerTask joins as a second consumer in milestone
// 10). Unlike the other app/ headers this one is not wrapped in extern "C":
// it carries a C++ type and has no caller in freertos.c to accommodate.
struct TelemetrySnapshot {
    telemetry::TelemetryPacket packet;
    // Kernel tick at the moment the packet was accepted. Compared against
    // kStaleThresholdMs above starting milestone 9's age/STALE logic; stored
    // since milestone 8 so the struct that crosses the task boundary did not
    // have to change then.
    uint32_t receivedTick;
    // Accepted (non-duplicate) packets published so far. radioRxTask decides
    // what counts as new vs. a duplicate delivery (hardware auto-retry after
    // a lost ACK) before calling app_telemetry_publish() — this field only
    // reflects that decision, it never re-derives it. Feeds the service-line
    // received-packet counter (docs/spec.md §4).
    uint32_t receivedCount;
    // Cumulative estimate of packets lost in transit, inferred from gaps
    // between consecutive accepted `seq` values — again decided in
    // radioRxTask, not here. Combined with receivedCount by the display for
    // loss % (docs/spec.md §4); both start at zero via the struct's
    // zero-initialisation.
    uint32_t lossCount;
    // False until the first valid packet arrives, so the UI can show
    // placeholders instead of presenting a zeroed packet as a reading.
    bool valid;
};

// Publishes a freshly received packet. radioRxTask is the only producer.
void app_telemetry_publish(const telemetry::TelemetryPacket& packet, uint16_t lost);

// Copies the latest state out, so the caller renders from its own copy at its
// own pace. `out` is always left fully defined: if the mutex cannot be taken
// it is zeroed, which reads as valid == false, so a caller that trusts the
// flag can never render indeterminate fields.
// Both functions hold the mutex for the assignments alone - no blocking call
// may ever run inside that critical section, which is precisely what makes an
// unbounded osMutexAcquire safe here, unlike the wait on the radio IRQ
// semaphore.
void app_telemetry_snapshot(TelemetrySnapshot& out);
