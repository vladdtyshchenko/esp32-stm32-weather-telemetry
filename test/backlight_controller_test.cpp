#include "backlight_controller.h"

#include <vector>
#include <gtest/gtest.h>

namespace {

struct Harness {
    brightness::BacklightController controller;
    std::vector<uint8_t> applied;
    std::vector<uint8_t> published;

    void sample(bool pressed, uint32_t tick) {
        controller.sample(pressed, tick,
            [&](uint8_t level) { applied.push_back(level); },
            [&](uint8_t level) {
                EXPECT_EQ(applied.size(), published.size() + 1);
                EXPECT_EQ(applied.back(), level);
                published.push_back(level);
            });
    }
};

TEST(BacklightController, IgnoresStartupHoldAndRequiresBothStableEdges) {
    Harness h{{100, true, 0}, {}, {}};
    h.sample(true, 5000);
    h.sample(false, 5005);
    h.sample(true, 5010);
    h.sample(false, 5015);
    h.sample(false, 5035);
    EXPECT_TRUE(h.applied.empty());

    h.sample(true, 5040);
    h.sample(false, 5059);
    h.sample(false, 5080);
    EXPECT_TRUE(h.applied.empty());

    h.sample(true, 5090);
    h.sample(true, 5110);
    h.sample(true, 9000);
    h.sample(false, 9005);
    h.sample(true, 9010);
    h.sample(false, 9015);
    h.sample(false, 9034);
    EXPECT_TRUE(h.applied.empty());
    h.sample(false, 9035);
    h.sample(false, 9040);
    EXPECT_EQ(h.applied, (std::vector<uint8_t>{50}));
    EXPECT_EQ(h.published, h.applied);
}

TEST(BacklightController, CyclesFromRestoredPresetAndLeavesIdleUnchanged) {
    Harness h{{50, false, UINT32_MAX - 10}, {}, {}};
    h.sample(false, 9);
    for (uint32_t start : {20u, 80u, 140u}) {
        h.sample(true, start);
        h.sample(true, start + 20);
        h.sample(false, start + 30);
        h.sample(false, start + 50);
    }
    h.sample(false, 6000);
    EXPECT_EQ(h.applied, (std::vector<uint8_t>{20, 100, 50}));
    EXPECT_EQ(h.published, h.applied);
}

}  // namespace
