// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>

// Whether a folder ignores letter case, decided by asking the file system, kept free of Qt so it
// can be unit-tested. Windows folders can be case-sensitive and macOS volumes case-insensitive,
// so the platform alone doesn't tell.
namespace Channel::PathCase {

// The path with the ASCII letters of its last part in the other case; empty when it has none.
[[nodiscard]] inline std::string SwapLastPartCase(std::string_view path) {
    const std::size_t slash = path.find_last_of('/');
    const std::size_t start = slash == std::string_view::npos ? 0 : slash + 1;
    std::string out(path);
    bool changed = false;
    for (std::size_t i = start; i < out.size(); ++i) {
        const char c = out[i];
        if (c >= 'a' && c <= 'z') {
            out[i] = static_cast<char>(c - 'a' + 'A');
            changed = true;
        } else if (c >= 'A' && c <= 'Z') {
            out[i] = static_cast<char>(c - 'A' + 'a');
            changed = true;
        }
    }
    return changed ? out : std::string{};
}

// True when the folder is found again under its name in the other case. `exists(path)` asks the
// file system. A folder that is missing, or whose name has no letters, gets `fallback`.
template <typename Exists>
[[nodiscard]] bool FolderIgnoresCase(std::string_view folder, Exists exists, bool fallback) {
    const std::string swapped = SwapLastPartCase(folder);
    if (swapped.empty() || !exists(std::string(folder))) {
        return fallback;
    }
    return exists(swapped);
}

} // namespace Channel::PathCase
