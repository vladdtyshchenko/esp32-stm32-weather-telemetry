#include "brightness_slot.h"

#include <gtest/gtest.h>

TEST(BrightnessSlot, RoundTripsPresetsWithLittleEndianGeneration) {
    for (uint8_t level : {20, 50, 100}) {
        const auto bytes = brightness::encode({level, 0x12345678});
        EXPECT_EQ(bytes[8], 0x78);
        EXPECT_EQ(bytes[11], 0x12);
        const auto record = brightness::decode(bytes);
        ASSERT_TRUE(record);
        EXPECT_EQ(record->level, level);
        EXPECT_EQ(record->generation, 0x12345678u);
    }
}

TEST(BrightnessSlot, RejectsCorruptAndUnsupportedRecords) {
    auto bytes = brightness::encode({50, 1});
    bytes[8] ^= 1;
    EXPECT_FALSE(brightness::decode(bytes));
    EXPECT_FALSE(brightness::decode(brightness::encode({99, 1})));
    EXPECT_FALSE(brightness::decode({}));
}

TEST(BrightnessSlot, ChoosesNewestValidSlotAcrossWrapAndBreaksTies) {
    using brightness::Record;
    using brightness::latest;
    EXPECT_EQ(latest({}, {}), -1);
    EXPECT_EQ(latest({}, Record{50, 3}), 1);
    EXPECT_EQ(latest(Record{50, 3}, {}), 0);
    EXPECT_EQ(latest(Record{50, UINT32_MAX}, Record{20, 0}), 1);
    EXPECT_EQ(latest(Record{50, 0}, Record{20, UINT32_MAX}), 0);
    EXPECT_EQ(latest(Record{50, 5}, Record{20, 5}), 0);
    EXPECT_EQ(latest(Record{50, 0}, Record{20, 0x80000000}), 0);
}

TEST(BrightnessSlot, MatchesTheWireChecksumAndIgnoresPadding) {
    auto bytes = brightness::encode({50, 0x12345678});
    EXPECT_EQ(bytes[12], 0xd4);
    EXPECT_EQ(bytes[13], 0x6a);
    EXPECT_EQ(bytes[14], 0xa3);
    EXPECT_EQ(bytes[15], 0x84);
    EXPECT_EQ(bytes.back(), 0);
    bytes.back() = 1;
    EXPECT_TRUE(brightness::decode(bytes));
}
