#include "startup_brightness.h"

#include <gtest/gtest.h>

TEST(StartupBrightness, AcceptsOnTimePublicationEvenWhenControllerWakesLate) {
    for (uint32_t elapsed : {999u, 1000u}) {
        brightness::StartupBrightness startup(50);
        startup.publish(20, 50 + elapsed);
        EXPECT_EQ(startup.resolve(2000), 20);
    }
}

TEST(StartupBrightness, LocksFallbackWhenDeadlineArrivesBeforePublication) {
    brightness::StartupBrightness startup(50);
    EXPECT_FALSE(startup.resolve(1049));
    EXPECT_EQ(startup.resolve(1050), 100);
    startup.publish(20, 1050);
    EXPECT_EQ(startup.resolve(1050), 100);
}

TEST(StartupBrightness, UsesPublicationAlreadyAvailableAtDeadline) {
    brightness::StartupBrightness startup(50);
    startup.publish(20, 1050);
    EXPECT_EQ(startup.resolve(1050), 20);
}

TEST(StartupBrightness, RejectsLatePublicationAndLocksFallback) {
    brightness::StartupBrightness startup(50);
    EXPECT_FALSE(startup.resolve(1049));
    EXPECT_EQ(startup.remaining(1049), 1u);
    startup.publish(20, 1051);
    EXPECT_EQ(startup.resolve(1051), 100);
    startup.publish(50, 1052);
    EXPECT_EQ(startup.resolve(1052), 100);
}

TEST(StartupBrightness, ResolvesImmediatelyOnFailureOrInvalidLevel) {
    brightness::StartupBrightness failed(50);
    failed.publish(std::nullopt, 51);
    EXPECT_EQ(failed.resolve(52), 100);
    brightness::StartupBrightness invalid(50);
    invalid.publish(99, 51);
    EXPECT_EQ(invalid.resolve(52), 100);
}

TEST(StartupBrightness, ExpiresAtDeadlineAcrossClockWrap) {
    brightness::StartupBrightness startup(UINT32_MAX - 499u);
    EXPECT_FALSE(startup.resolve(499));
    EXPECT_EQ(startup.resolve(500), 100);
    startup.publish(20, 500);
    EXPECT_EQ(startup.resolve(500), 100);
}
