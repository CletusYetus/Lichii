// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/grid_math.h"

using namespace Channel::Grid;

TEST_CASE("Channel grid shape follows the window", "[channel][grid]") {
    REQUIRE(ShapeFor(1100, 600).columns == 4);
    REQUIRE(ShapeFor(600, 600).columns == 3);   // never fewer than three
    REQUIRE(ShapeFor(4000, 2000).columns == 6); // never more than six
    REQUIRE(ShapeFor(1100, 600).rows == 3);
    REQUIRE(ShapeFor(1100, 300).rows == 2);
    REQUIRE(PageCount(0, {4, 3}) == 1);
    REQUIRE(PageCount(12, {4, 3}) == 1);
    REQUIRE(PageCount(13, {4, 3}) == 2);
}

TEST_CASE("Channel grid cursor moves across pages and into the bar", "[channel][grid]") {
    const Shape s{4, 3};
    // Inside a page.
    REQUIRE(Step(0, 30, s, Move::Right).index == 1);
    REQUIRE(Step(5, 30, s, Move::Up).index == 1);
    REQUIRE(Step(1, 30, s, Move::Down).index == 5);
    // Left edge of page 0 stays; right edge goes to the same row on the next page.
    REQUIRE(Step(4, 30, s, Move::Left).index == 4);
    REQUIRE(Step(3, 30, s, Move::Right).index == 12);
    REQUIRE(Step(7, 30, s, Move::Right).index == 16);
    REQUIRE(Step(16, 30, s, Move::Left).index == 7);
    // Next page shorter than the row: land on the last tile.
    REQUIRE(Step(23, 25, s, Move::Right).index == 24);
    REQUIRE(Step(11, 13, s, Move::Right).index == 12);
    // Down from the bottom row, or with no tile below, goes to the bar.
    REQUIRE(Step(9, 30, s, Move::Down).to_bar);
    REQUIRE(Step(2, 5, s, Move::Down).to_bar);
    REQUIRE_FALSE(Step(0, 5, s, Move::Down).to_bar);
    // Empty grid.
    REQUIRE(Step(0, 0, s, Move::Right).index == -1);
    REQUIRE(Step(0, 0, s, Move::Down).to_bar);
}
