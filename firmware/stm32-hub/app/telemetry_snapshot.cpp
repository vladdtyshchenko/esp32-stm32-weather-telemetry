#include "telemetry_snapshot.h"

void LogSchedule::skipPast(uint32_t now) {
    if (static_cast<int32_t>(now - next_) >= 0) {
        next_ += (1 + (now - next_) / kLogIntervalTicks) * kLogIntervalTicks;
    }
}

bool LogSchedule::takeDue(uint32_t now, uint32_t& scheduled) {
    if (static_cast<int32_t>(now - next_) < 0) {
        return false;
    }
    scheduled = next_;
    next_ += kLogIntervalTicks;
    return true;
}

bool SnapshotQueue::push(const ScheduledRow& row) {
    if (size_ == kCapacity) {
        return false;
    }
    rows_[(head_ + size_) % kCapacity] = row;
    ++size_;
    return true;
}

bool SnapshotQueue::peek(ScheduledRow& row) const {
    if (size_ == 0) {
        return false;
    }
    row = rows_[head_];
    return true;
}

void SnapshotQueue::release() {
    head_ = (head_ + 1) % kCapacity;
    --size_;
}
