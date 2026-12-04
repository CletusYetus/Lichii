// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Whether names inside a folder ignore letter case, decided by asking the file system inside that
// folder, kept free of Qt so it can be unit-tested. Windows sets this per folder (a case-sensitive
// folder can sit in one that isn't) and macOS volumes go either way, so neither the platform nor
// the folder's parent tells.
namespace Channel::PathCase {

// The name with its ASCII letters in the other case; empty when it has none.
[[nodiscard]] inline std::string SwapCase(std::string_view name) {
    std::string out(name);
    bool changed = false;
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
            changed = true;
        } else if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
            changed = true;
        }
    }
    return changed ? out : std::string{};
}

// Judged from the folder's own entries: `names` lists them and `found(name)` asks the file system
// whether `name` opens inside the folder. One entry looked up in the other case decides it, unless
// the folder also lists that spelling, which is then a separate entry. Empty when no entry has a
// letter to try (or the folder is empty), so the caller can ask again later.
template <typename Found>
[[nodiscard]] std::optional<bool> LookupIgnoresCase(const std::vector<std::string>& names,
                                                    Found found) {
    for (const std::string& name : names) {
        const std::string swapped = SwapCase(name);
        if (swapped.empty()) {
            continue;
        }
        if (std::find(names.begin(), names.end(), swapped) != names.end()) {
            return false;
        }
        return found(swapped);
    }
    return std::nullopt;
}

} // namespace Channel::PathCase
