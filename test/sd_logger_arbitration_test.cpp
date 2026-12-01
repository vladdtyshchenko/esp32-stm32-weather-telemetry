#include "sd_logger_arbitration.h"

#include <gtest/gtest.h>

TEST(SdLoggerArbitration, PrioritizesDueRowsUntilTheyAreConfirmed) {
    SdLoggerArbitration work;
    work.postBrightness(20);
    ASSERT_TRUE(work.postRow({10000, {}}));
    ASSERT_TRUE(work.postRow({20000, {}}));

    EXPECT_EQ(std::get<ScheduledRow>(work.begin(true)).tick, 10000u);
    EXPECT_EQ(std::get<ScheduledRow>(work.begin(true)).tick, 10000u);
    work.confirmRow();
    EXPECT_EQ(std::get<ScheduledRow>(work.begin(true)).tick, 20000u);
    work.confirmRow();
    EXPECT_EQ(std::get<uint8_t>(work.begin(true)), 20);
}

TEST(SdLoggerArbitration, ReplacesPendingAndKeepsTheInFlightValue) {
    SdLoggerArbitration work;
    work.postBrightness(50);
    work.postBrightness(20);
    const auto inFlight = work.begin(true);
    work.postBrightness(100);
    work.postBrightness(50);

    EXPECT_EQ(std::get<uint8_t>(inFlight), 20);
    EXPECT_EQ(std::get<uint8_t>(work.begin(true)), 50);
    EXPECT_TRUE(std::holds_alternative<std::monostate>(work.begin(true)));
}

TEST(SdLoggerArbitration, AbandonsFailedSaveAndPreservesQueuedRowsDuringOutage) {
    SdLoggerArbitration work;
    ASSERT_TRUE(work.postRow({10000, {}}));
    work.postBrightness(20);
    EXPECT_EQ(std::get<uint8_t>(work.begin(false)), 20);
    EXPECT_TRUE(std::holds_alternative<std::monostate>(work.begin(false)));

    work.postBrightness(50);
    EXPECT_EQ(std::get<ScheduledRow>(work.begin(true)).tick, 10000u);
    work.confirmRow();
    EXPECT_EQ(std::get<uint8_t>(work.begin(true)), 50);
    EXPECT_TRUE(std::holds_alternative<std::monostate>(work.begin(true)));
}
