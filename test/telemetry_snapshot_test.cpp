#include "telemetry_snapshot.h"

#include <gtest/gtest.h>

TEST(TelemetrySchedule, KeepsTheTenSecondGridAcrossDelaysAndWrap) {
    LogSchedule grid(UINT32_MAX - 9999);
    uint32_t tick = 0;
    EXPECT_FALSE(grid.takeDue(UINT32_MAX, tick));
    ASSERT_TRUE(grid.takeDue(0, tick));
    EXPECT_EQ(tick, 0u);
    ASSERT_TRUE(grid.takeDue(21000, tick));
    EXPECT_EQ(tick, 10000u);
    ASSERT_TRUE(grid.takeDue(21000, tick));
    EXPECT_EQ(tick, 20000u);
    EXPECT_FALSE(grid.takeDue(21000, tick));
    EXPECT_EQ(grid.next(), 30000u);
}

TEST(TelemetryQueue, DelayedSyncHoldsHeadAndOverflowPreservesFifo) {
    SnapshotQueue queue;
    LogSchedule captures;
    for (std::size_t i = 1; i <= SnapshotQueue::kCapacity; ++i) {
        uint32_t tick = 0;
        ASSERT_TRUE(captures.takeDue(i * kLogIntervalTicks, tick));
        ASSERT_TRUE(queue.push({tick, {}}));
    }
    EXPECT_FALSE(queue.push({captures.next(), {}}));
    ScheduledRow row{};
    ASSERT_TRUE(queue.peek(row));
    EXPECT_EQ(row.tick, kLogIntervalTicks);
    ASSERT_TRUE(queue.peek(row));
    EXPECT_EQ(row.tick, kLogIntervalTicks);
    for (std::size_t i = 1; i <= SnapshotQueue::kCapacity; ++i) {
        ASSERT_TRUE(queue.peek(row));
        EXPECT_EQ(row.tick, i * kLogIntervalTicks);
        queue.release();
    }
    EXPECT_FALSE(queue.peek(row));
}

TEST(TelemetrySchedule, RemountSkipsMissedAttemptsAndKeepsTheGrid) {
    LogSchedule remount;
    remount.skipPast(9999);
    EXPECT_EQ(remount.next(), 10000u);
    remount.skipPast(10000);
    EXPECT_EQ(remount.next(), 20000u);
    remount.skipPast(43000);
    EXPECT_EQ(remount.next(), 50000u);
}
