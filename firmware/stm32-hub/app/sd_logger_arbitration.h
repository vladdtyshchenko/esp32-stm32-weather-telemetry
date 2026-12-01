#pragma once

#include "telemetry_snapshot.h"

#include <optional>
#include <variant>

using SdLoggerOperation = std::variant<std::monostate, ScheduledRow, uint8_t>;

// The caller holds a short critical section while posting, selecting, or
// acknowledging work. Card I/O happens with the critical section released.
class SdLoggerArbitration {
public:
    bool postRow(const ScheduledRow& row) { return rows_.push(row); }
    void postBrightness(uint8_t level) { pendingBrightness_ = level; }

    SdLoggerOperation begin(bool canWriteRows);
    void confirmRow() { rows_.release(); }

private:
    SnapshotQueue rows_;
    std::optional<uint8_t> pendingBrightness_;
};
