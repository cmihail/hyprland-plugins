#include <gtest/gtest.h>

#include "../reentry_guard.hpp"

TEST(ReentryGuard, SetsTheFlagOnlyInsideTheScope) {
    bool replaying = false;
    {
        CReentryGuard guard(replaying);
        EXPECT_TRUE(replaying);
    }
    EXPECT_FALSE(replaying);
}

TEST(ReentryGuard, NestedScopesKeepTheFlagUntilTheOuterOneEnds) {
    bool replaying = false;
    {
        CReentryGuard outer(replaying);
        {
            CReentryGuard inner(replaying);
            EXPECT_TRUE(replaying);
        }
        EXPECT_TRUE(replaying);
    }
    EXPECT_FALSE(replaying);
}

TEST(ReentryGuard, ResetsWhenTheScopeIsLeftByAnException) {
    bool replaying = false;
    try {
        CReentryGuard guard(replaying);
        throw 1;
    } catch (int) {}
    EXPECT_FALSE(replaying);
}
