// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <set>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/path_case.h"

using namespace Channel::PathCase;

namespace {
std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return s;
}
} // namespace

TEST_CASE("Path case swaps only the last part", "[channel][path_case]") {
    REQUIRE(SwapLastPartCase("/media/Games") == "/media/gAMES");
    REQUIRE(SwapLastPartCase("C:/Roms/abc") == "C:/Roms/ABC");
    REQUIRE(SwapLastPartCase("/media/123").empty());
}

TEST_CASE("Folder case rule comes from the file system", "[channel][path_case]") {
    // A case-sensitive folder (Linux, or a case-sensitive Windows directory): only the exact name.
    const std::set<std::string> sensitive{"/media/Games"};
    const auto exists_sensitive = [&](const std::string& p) { return sensitive.contains(p); };
    REQUIRE_FALSE(FolderIgnoresCase("/media/Games", exists_sensitive, true));

    // A case-insensitive folder (Windows, or a default macOS volume): any case finds it.
    const auto exists_insensitive = [](const std::string& p) {
        return Lower(p) == "/volumes/games";
    };
    REQUIRE(FolderIgnoresCase("/Volumes/Games", exists_insensitive, false));

    // A missing folder, or one whose name has no letters, uses the platform's usual rule.
    REQUIRE(FolderIgnoresCase("/gone/Games", exists_sensitive, true));
    REQUIRE_FALSE(FolderIgnoresCase("/gone/Games", exists_sensitive, false));
    const std::set<std::string> numbered{"/media/123"};
    const auto exists_numbered = [&](const std::string& p) { return numbered.contains(p); };
    REQUIRE(FolderIgnoresCase("/media/123", exists_numbered, true));
}
