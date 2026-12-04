// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/launcher_style.h"

TEST_CASE("Style chooser appears once per release", "[channel][launcher_style]") {
    using Channel::NeverAsked;
    using Channel::ShouldAskLauncherStyle;
    // First start of any build.
    REQUIRE(ShouldAskLauncherStyle(457, NeverAsked, false));
    REQUIRE(ShouldAskLauncherStyle(0, NeverAsked, false));
    // Same release again: never.
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, 457, false));
    REQUIRE_FALSE(ShouldAskLauncherStyle(0, 0, false));
    // A new release asks again, in either direction.
    REQUIRE(ShouldAskLauncherStyle(458, 457, false));
    REQUIRE(ShouldAskLauncherStyle(457, 458, false));
    REQUIRE(ShouldAskLauncherStyle(0, 457, false));
    // Never while a game is launched from the command line.
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, NeverAsked, true));
    REQUIRE_FALSE(ShouldAskLauncherStyle(458, 457, true));
}
