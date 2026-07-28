#pragma once

#include <cstdint>

#include "telemetry_packet.h"

// Age threshold (docs/spec.md §3.4) past which the hub considers the link
// stale. The hub's own choice, independent of the node's transmit cadence —
// deliberately not expressed as a multiple of the node's SENSOR_INTERVAL in
// code, the same reasoning kIrqTimeoutMs's comment in radio_rx_task.cpp gives
// for staying decoupled from this very constant. In tick units so it compares
// directly against receivedTick below (configTICK_RATE_HZ = 1000, so ticks
// are milliseconds). Lives here rather than per-file (contrast kIrqTimeoutMs)
// because it has two real consumers across milestones: displayTask now,
// sdLoggerTask's age_s in milestone 10 — one definition, not two copies that
// can drift apart.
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

    // now is the caller's own osKernelGetTickCount() - kept as a parameter
    // rather than read in here, so this header stays free of any RTOS
    // include. Age/staleness/loss% are properties of the snapshot's data,
    // not of whatever happens to be displaying it; milestone 10's logger
    // reuses these directly for age_s instead of re-deriving the same tick
    // arithmetic a second time.
    uint32_t ageMs(uint32_t now) const { return now - receivedTick; }

    // !valid forces stale on its own: receivedTick is zero before the first
    // packet ever arrives, so age alone would read "fresh" for the first
    // kStaleThresholdMs after boot with no packet at all, which spec.md §5
    // rules out ("screen never presents stale data as fresh").
    bool isStale(uint32_t now) const { return !valid || ageMs(now) > kStaleThresholdMs; }

    uint32_t lossPercent() const {
        // Both the sum and the multiply run in uint64_t: receivedCount +
        // lossCount can itself wrap a uint32_t before the multiply even
        // starts, and a percentage past 100 would break the fixed-width
        // service line field (display_task.cpp) that assumes 0-100. The
        // extra width costs one software division call on Cortex-M4,
        // negligible next to a value refreshed once a second.
        const uint64_t total = static_cast<uint64_t>(receivedCount) + lossCount;
        if (!total) {
            return 0;
        }
        return static_cast<uint32_t>((static_cast<uint64_t>(lossCount) * 100) / total);
    }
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
