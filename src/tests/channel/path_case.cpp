// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/path_case.h"

using namespace Channel::PathCase;

namespace {

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return s;
}

// A made-up file system where each folder has its own case rule, as Windows allows.
struct Folder {
    std::vector<std::string> names;
    bool ignores_case = false;
};

std::optional<bool> Probe(const std::map<std::string, Folder>& system, const std::string& path) {
    const Folder& folder = system.at(path);
    return LookupIgnoresCase(folder.names, [&folder](const std::string& name) {
        return std::any_of(folder.names.begin(), folder.names.end(), [&](const std::string& n) {
            return folder.ignores_case ? Lower(n) == Lower(name) : n == name;
        });
    });
}

} // namespace

TEST_CASE("Path case swaps every letter of a name", "[channel][path_case]") {
    REQUIRE(SwapCase("Games") == "gAMES");
    REQUIRE(SwapCase("abc.NSP") == "ABC.nsp");
    REQUIRE(SwapCase("123").empty());
}

TEST_CASE("Folder case rule comes from inside the folder", "[channel][path_case]") {
    const std::map<std::string, Folder> system{
        // A case-insensitive drive holding a case-sensitive folder.
        {"C:/", {{"Roms", "Saves"}, true}},
        {"C:/Roms", {{"Zelda.nsp", "zelda.nsp"}, false}},
        {"C:/Games", {{"Mario.nsp"}, false}},
        {"C:/Saves", {{"Player"}, true}},
        // Two distinct folders spelled alike on a case-sensitive disk.
        {"/media", {{"Games", "gAMES"}, false}},
        // Nothing with a letter to try.
        {"/numbers", {{"123", "4.5"}, false}},
        {"/empty", {{}, false}},
    };
    REQUIRE(Probe(system, "C:/") == true);
    REQUIRE(Probe(system, "C:/Saves") == true);
    // The parent ignores case, the folder does not: the folder's own rule counts.
    REQUIRE(Probe(system, "C:/Roms") == false);
    REQUIRE(Probe(system, "C:/Games") == false);
    // Another entry with the swapped spelling is a separate entry, not the same one found again.
    REQUIRE(Probe(system, "/media") == false);
    REQUIRE_FALSE(Probe(system, "/numbers").has_value());
    REQUIRE_FALSE(Probe(system, "/empty").has_value());
}
