#include <gtest/gtest.h>
#include <linux/input-event-codes.h>

#include "../../radial-menu/click_filter.hpp"
#include "press_guard.hpp"

TEST(PressGuardTest, HeldAndReplayedPressRunsCommandOnce) {
    RadialMenu::CClickFilter filter;
    filter.config.buttonA = BTN_LEFT;
    filter.config.buttonB = BTN_MIDDLE;
    int runs = 0;

    const auto held = filter.onPress(BTN_LEFT, 0, {10, 10});
    ASSERT_TRUE(held.consume);
    runs += !shouldIgnoreButtonEvent(held.consume, true);

    const auto released = filter.onRelease(BTN_LEFT, 50);
    ASSERT_TRUE(released.replayPress);
    runs += !shouldIgnoreButtonEvent(false, true);

    EXPECT_EQ(runs, 1);
}

TEST(PressGuardTest, CancelledReleaseStillEndsDrag) {
    EXPECT_FALSE(shouldIgnoreButtonEvent(true, false));
}
