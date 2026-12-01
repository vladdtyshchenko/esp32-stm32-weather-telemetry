#include "brightness_store.h"

#include <gtest/gtest.h>

namespace {

class FakeStorage : public brightness::SlotStorage {
public:
    bool size(std::size_t& bytes) override { bytes = length; return true; }
    bool reset() override { length = 0; return true; }
    bool read(unsigned index, brightness::Slot& bytes) override {
        if (unreadable[index]) {
            return false;
        }
        bytes = slots[index];
        return true;
    }
    bool write(unsigned index, const brightness::Slot& bytes) override {
        if (tearWrite) {
            slots[index] = {};
            slots[index][0] = bytes[0];
            return false;
        }
        slots[index] = bytes;
        length = (index + 1) * bytes.size() > length ? (index + 1) * bytes.size() : length;
        return true;
    }
    bool sync() override { return !failSync; }

    brightness::Slot slots[2]{};
    std::size_t length = 0;
    bool tearWrite = false;
    bool unreadable[2]{};
    bool failSync = false;
};

TEST(BrightnessStore, RejectsIncompleteAllocationAndReinitializesOnSave) {
    FakeStorage media;
    brightness::Store store(media);
    media.length = 512;
    media.slots[0] = brightness::encode({50, 17});
    EXPECT_FALSE(store.restore());
    ASSERT_TRUE(store.save(20));
    EXPECT_EQ(store.restore(), 20);
    EXPECT_EQ(brightness::decode(media.slots[0])->generation, 0u);
    EXPECT_FALSE(brightness::decode(media.slots[1]));
}

TEST(BrightnessStore, PreservesPriorRecordOnTornWrite) {
    FakeStorage media;
    brightness::Store store(media);
    ASSERT_TRUE(store.save(50));
    media.tearWrite = true;
    EXPECT_FALSE(store.save(20));
    EXPECT_EQ(store.restore(), 50);
}

TEST(BrightnessStore, RechecksBothSlotsAfterAmbiguousSync) {
    FakeStorage media;
    brightness::Store store(media);
    ASSERT_TRUE(store.save(50));
    media.failSync = true;
    EXPECT_FALSE(store.save(20));
    media.failSync = false;
    media.tearWrite = true;
    EXPECT_FALSE(store.save(100));
    EXPECT_EQ(store.restore(), 20);
}

TEST(BrightnessStore, RestoresTheReadableSlotWhenItsPeerReturnsAReadError) {
    for (unsigned badSlot : {0u, 1u}) {
        FakeStorage media;
        brightness::Store store(media);
        media.length = 1024;
        media.slots[1 - badSlot] = brightness::encode({50, 17});
        media.unreadable[badSlot] = true;
        EXPECT_EQ(store.restore(), 50) << "Unreadable slot " << badSlot;
    }
}

TEST(BrightnessStore, RefusesToWriteWhenEitherSlotCannotBeRead) {
    FakeStorage media;
    brightness::Store store(media);
    ASSERT_TRUE(store.save(50));
    for (bool& unreadable : media.unreadable) {
        unreadable = true;
        EXPECT_FALSE(store.save(20));
        unreadable = false;
    }
    EXPECT_EQ(store.restore(), 50);
}

}  // namespace
