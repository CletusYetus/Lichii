// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <deque>
#include <functional>

#include <QElapsedTimer>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "common/common_types.h"
#include "lichii/channel/pointer_math.h"

namespace Core::HID {
class HIDCore;
}

namespace Channel {

// Laser pointers for up to eight players over Lichii's own screens. Each connected player's gyro
// (or right stick, for controllers without one) moves a dot in that player's colour; hovering and
// A act through ordinary mouse events on the widget under the dot, so every Channel page works
// with it unchanged. The layer reads no input at all while it is inactive: SetActive follows the
// emulation state, never a page, and is off while a game runs.
class PointerLayer final : public QWidget {
    Q_OBJECT

public:
    static constexpr int MaxPlayers = 8;

    PointerLayer(Core::HID::HIDCore& hid_core, QWidget* parent);
    ~PointerLayer() override;

    void SetEmulationState(Pointer::EmulationState state);
    bool IsActive() const {
        return active;
    }

    // Shown only above these widgets (the Channel home and its pages); hidden elsewhere.
    void SetEnabledFor(std::function<bool()> enabled);

    // A press of A by a player on whatever is under their pointer, for tests and the mouse.
    void Click(int player);

signals:
    void ActiveChanged(bool active);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    struct Player {
        bool connected = false;
        bool visible = false;
        bool seen_gyro = false;
        Pointer::Vec position;
        Pointer::Vec velocity;
        std::deque<QPointF> trail;
        u64 buttons = 0;
        qint64 recentre_since = -1;
        qint64 last_motion = 0;
    };

    void SetActive(bool active);
    void Poll();
    void Hover(int player);
    void SendKey(int player, int key);
    QWidget* TargetAt(QPointF position) const;

    Core::HID::HIDCore& hid_core;
    std::function<bool()> enabled_for;
    std::array<Player, MaxPlayers> players{};
    QTimer poll_timer;
    QElapsedTimer clock;
    qint64 last_poll = 0;
    bool active = false;
    bool prime = false;    // First poll after activation only records held buttons.
    bool sending = false;  // Our own synthetic mouse events, which must not move player 1.
    Pointer::EmulationState state = Pointer::EmulationState::Stopped;
};

} // namespace Channel
