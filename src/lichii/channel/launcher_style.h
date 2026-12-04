// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

// Pure rules for the home screen style chooser, kept free of Qt so they can be unit-tested.
namespace Channel {

// launcher_style_asked_release before the chooser was ever shown.
inline constexpr std::uint32_t NeverAsked = 0xFFFFFFFFu;

// Whether the style chooser should appear at this start. It appears once per release: on the very
// first start, and again whenever the release number changes. Local builds carry release 0, so they
// ask once and then remember 0. Never while launching a game from the command line.
[[nodiscard]] constexpr bool ShouldAskLauncherStyle(std::uint32_t build, std::uint32_t asked,
                                                    bool launching_content) {
    if (launching_content) {
        return false;
    }
    return asked == NeverAsked || asked != build;
}

} // namespace Channel
