#pragma once

#include "telemetry_state.h"

#include <array>
#include <cstddef>

constexpr uint32_t kLogIntervalTicks = 10000;

struct ScheduledRow {
    uint32_t tick;
    TelemetrySnapshot snapshot;
    uint32_t ageTicks = 0;
};

class LogSchedule {
public:
    explicit LogSchedule(uint32_t start = 0) : next_(start + kLogIntervalTicks) {}
    uint32_t next() const { return next_; }
    void skipPast(uint32_t now);
    bool takeDue(uint32_t now, uint32_t& scheduled);

private:
    uint32_t next_;
};

// The caller serializes access. The logger copies the head and releases it
// only after committing the row to the card.
class SnapshotQueue {
public:
    static constexpr std::size_t kCapacity = 8;
    bool push(const ScheduledRow& row);
    bool peek(ScheduledRow& row) const;
    void release();

private:
    std::array<ScheduledRow, kCapacity> rows_{};
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};
