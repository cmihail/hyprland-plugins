#include <gtest/gtest.h>

#include <clocale>

#include "ipc.hpp"

using namespace RadialMenu;

TEST(Ipc, FormatsOpenWithOneDecimal) {
    EXPECT_EQ(openMessage("DP-1", 812.25, 40), "open DP-1 812.2 40.0");
}

TEST(Ipc, IgnoresTheLocale) {
    const char* old = std::setlocale(LC_NUMERIC, "de_DE.UTF-8");
    EXPECT_EQ(formatNumber(1.5), "1.5");
    if (old)
        std::setlocale(LC_NUMERIC, "C");
}
