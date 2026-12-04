// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>

// Paged tile grid of the Channel home, free of Qt so it can be unit-tested.
namespace Channel::Grid {

struct Shape {
    int columns;
    int rows;
};

// Columns follow the width the way the library grid does: as many tiles of at least min_tile as
// fit, between 3 and 6. Three rows when there is room for them, two on short windows.
[[nodiscard]] constexpr Shape ShapeFor(int width, int height, int min_tile = 220, int gap = 24) {
    const int columns = std::clamp((width + gap) / std::max(1, min_tile + gap), 3, 6);
    const int tile_w = (width - gap * (columns - 1)) / columns;
    const int tile_h = tile_w * 9 / 16;
    const int rows = (tile_h * 3 + gap * 2) <= height ? 3 : 2;
    return {columns, rows};
}

[[nodiscard]] constexpr int PageSize(Shape shape) {
    return shape.columns * shape.rows;
}

[[nodiscard]] constexpr int PageCount(int items, Shape shape) {
    return std::max(1, (items + PageSize(shape) - 1) / PageSize(shape));
}

enum class Move { Left, Right, Up, Down };

struct Cursor {
    int index;       // Absolute tile index, or -1 when focus left the grid.
    bool to_bar;     // Moved down out of the last row: focus goes to the bottom bar.
};

// Moves the selection one step. Left and right wrap onto the previous and next page; down from the
// bottom row (or past the last tile) leaves the grid for the bar; up from the top row stays.
[[nodiscard]] constexpr Cursor Step(int index, int items, Shape shape, Move move) {
    if (items <= 0) {
        return {-1, move == Move::Down};
    }
    index = std::clamp(index, 0, items - 1);
    const int page_size = PageSize(shape);
    const int page = index / page_size;
    const int slot = index % page_size;
    const int col = slot % shape.columns;
    const int row = slot / shape.columns;
    switch (move) {
    case Move::Left:
        if (col > 0) {
            return {index - 1, false};
        }
        if (page > 0) {
            // Last column of the same row on the previous page.
            return {(page - 1) * page_size + row * shape.columns + shape.columns - 1, false};
        }
        return {index, false};
    case Move::Right: {
        if (col < shape.columns - 1 && index + 1 < items) {
            return {index + 1, false};
        }
        const int next = (page + 1) * page_size + row * shape.columns;
        if (next < items) {
            return {next, false};
        }
        if ((page + 1) * page_size < items) {
            return {items - 1, false};
        }
        return {index, false};
    }
    case Move::Up:
        return {row > 0 ? index - shape.columns : index, false};
    case Move::Down:
        if (row < shape.rows - 1 && index + shape.columns < items &&
            (index + shape.columns) / page_size == page) {
            return {index + shape.columns, false};
        }
        return {index, true};
    }
    return {index, false};
}

} // namespace Channel::Grid
