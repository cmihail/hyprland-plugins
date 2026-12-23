#include <gtest/gtest.h>

#include "click_filter.hpp"

using namespace RadialMenu;

namespace {
constexpr uint32_t LEFT = 272, RIGHT = 273, MIDDLE = 274, BACK = 275;
}

TEST(ClickFilter, RightThenMiddleOpensMenu) {
    CClickFilter f;
    auto         d = f.onPress(RIGHT, 1000, {10, 10});
    EXPECT_TRUE(d.consume);
    EXPECT_TRUE(d.armTimer);
    d = f.onPress(MIDDLE, 1030, {10, 10});
    EXPECT_TRUE(d.consume);
    EXPECT_TRUE(d.openMenu);
    EXPECT_TRUE(d.disarmTimer);
    EXPECT_FALSE(d.replayPress);
    EXPECT_EQ(f.heldButton(), RIGHT);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);
}

TEST(ClickFilter, MiddleThenRightOpensMenu) {
    CClickFilter f;
    f.onPress(MIDDLE, 1000, {10, 10});
    auto d = f.onPress(RIGHT, 1050, {10, 10});
    EXPECT_TRUE(d.openMenu);
    EXPECT_EQ(f.heldButton(), MIDDLE);
}

TEST(ClickFilter, SecondPressAfterWindowIsNotAChord) {
    CClickFilter f;
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onPress(MIDDLE, 1200, {10, 10});
    EXPECT_FALSE(d.openMenu);
    EXPECT_FALSE(d.consume);
    EXPECT_TRUE(d.replayPress);
    EXPECT_EQ(f.state(), CClickFilter::eState::PASSING);
}

TEST(ClickFilter, TimeoutReplaysPressAndPassesRelease) {
    CClickFilter f;
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onTimeout();
    EXPECT_TRUE(d.replayPress);
    EXPECT_EQ(f.heldPressTimeMs(), 1000u);
    EXPECT_EQ(f.state(), CClickFilter::eState::PASSING);
    d = f.onPress(MIDDLE, 1100, {10, 10});
    EXPECT_FALSE(d.consume);
    EXPECT_FALSE(d.openMenu);
    d = f.onRelease(RIGHT, 1300);
    EXPECT_FALSE(d.consume);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);
}

TEST(ClickFilter, QuickClickReplaysPressBeforeRelease) {
    CClickFilter f;
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onRelease(RIGHT, 1040);
    EXPECT_TRUE(d.replayPress);
    EXPECT_TRUE(d.disarmTimer);
    EXPECT_FALSE(d.consume);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);
}

TEST(ClickFilter, DragReplaysThePressAndPassesTheRest) {
    CClickFilter f;
    f.onPress(MIDDLE, 1000, {10, 10});
    auto d = f.onMotion({14, 10});
    EXPECT_FALSE(d.replayPress);
    d = f.onMotion({30, 10});
    EXPECT_TRUE(d.replayPress);
    EXPECT_TRUE(d.disarmTimer);
    EXPECT_EQ(f.state(), CClickFilter::eState::PASSING);
    d = f.onRelease(MIDDLE, 1300);
    EXPECT_FALSE(d.consume);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);
}

TEST(ClickFilter, OtherButtonsPassUntouched) {
    CClickFilter f;
    auto         d = f.onPress(LEFT, 1000, {10, 10});
    EXPECT_FALSE(d.consume);
    d = f.onRelease(LEFT, 1010);
    EXPECT_FALSE(d.consume);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);
}

TEST(ClickFilter, OtherButtonWhileHeldReplaysThePress) {
    CClickFilter f;
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onPress(LEFT, 1010, {10, 10});
    EXPECT_TRUE(d.replayPress);
    EXPECT_FALSE(d.consume);
    EXPECT_FALSE(d.openMenu);
    EXPECT_EQ(f.state(), CClickFilter::eState::PASSING);
}

TEST(ClickFilter, ReleaseOfOtherButtonWhileHeldIsIgnored) {
    CClickFilter f;
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onRelease(LEFT, 1010);
    EXPECT_FALSE(d.consume);
    EXPECT_FALSE(d.replayPress);
    EXPECT_EQ(f.state(), CClickFilter::eState::HELD);
}

TEST(ClickFilter, ConfiguredButtonsAreUsed) {
    CClickFilter f;
    f.config.buttonA = RIGHT;
    f.config.buttonB = BACK;
    EXPECT_FALSE(f.onPress(LEFT, 1000, {0, 0}).consume);
    f.onRelease(LEFT, 1010);
    EXPECT_TRUE(f.onPress(BACK, 1100, {0, 0}).consume);
    EXPECT_FALSE(f.onPress(MIDDLE, 1110, {0, 0}).openMenu);
    f.reset();
    f.onPress(BACK, 1200, {0, 0});
    EXPECT_TRUE(f.onPress(RIGHT, 1220, {0, 0}).openMenu);
}

namespace {
CClickFilter filterWithBothChords() {
    CClickFilter f;
    f.config.buttonA        = LEFT;
    f.config.buttonB        = MIDDLE;
    f.config.notificationsA = RIGHT;
    f.config.notificationsB = MIDDLE;
    return f;
}
}

TEST(ClickFilter, SecondButtonDecidesBetweenTheChords) {
    auto f = filterWithBothChords();
    f.onPress(MIDDLE, 1000, {10, 10});
    auto d = f.onPress(RIGHT, 1030, {10, 10});
    EXPECT_TRUE(d.consume);
    EXPECT_TRUE(d.disarmTimer);
    EXPECT_TRUE(d.openNotifications);
    EXPECT_FALSE(d.openMenu);
    EXPECT_EQ(f.state(), CClickFilter::eState::IDLE);

    f.onPress(MIDDLE, 2000, {10, 10});
    d = f.onPress(LEFT, 2030, {10, 10});
    EXPECT_TRUE(d.openMenu);
    EXPECT_FALSE(d.openNotifications);

    f.onPress(RIGHT, 3000, {10, 10});
    EXPECT_TRUE(f.onPress(MIDDLE, 3030, {10, 10}).openNotifications);
}

TEST(ClickFilter, ButtonsOfDifferentChordsAreNotAChord) {
    auto f = filterWithBothChords();
    f.onPress(LEFT, 1000, {10, 10});
    auto d = f.onPress(RIGHT, 1030, {10, 10});
    EXPECT_TRUE(d.replayPress);
    EXPECT_FALSE(d.consume);
    EXPECT_FALSE(d.openMenu);
    EXPECT_FALSE(d.openNotifications);
}

TEST(ClickFilter, NotificationsChordRespectsTheWindow) {
    auto f = filterWithBothChords();
    f.onPress(RIGHT, 1000, {10, 10});
    auto d = f.onPress(MIDDLE, 1200, {10, 10});
    EXPECT_TRUE(d.replayPress);
    EXPECT_FALSE(d.openNotifications);
}

TEST(ClickFilter, NotificationsChordIsOffByDefault) {
    CClickFilter f;
    f.config.buttonA = LEFT;
    EXPECT_FALSE(f.onPress(RIGHT, 1000, {10, 10}).consume);
    EXPECT_FALSE(f.isChordButton(0));
}
