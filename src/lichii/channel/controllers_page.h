// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QWidget>

class ControllerNavigation;

namespace Core::HID {
class HIDCore;
}

namespace Channel {

// The Controllers page of the Channel home: eight player cards in two rows, each in its player's
// colour. A card can be disconnected or connected, and two players swap places by picking one card
// and then the other (or with L and R on the picked card). Changes go straight to the player
// settings and the emulated controllers, the same store the input settings use.
class ControllersPage final : public QWidget {
    Q_OBJECT

public:
    ControllersPage(Core::HID::HIDCore& hid_core, QWidget* parent);

    // Players can't be rearranged while a game runs or is suspended.
    void SetEditable(bool editable);

signals:
    void Changed();
    void Closed();
    void InputSettingsRequested();

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    enum class Action { Connection, Settings, Done, Count };

    QRectF CardRect(int player) const;
    QRectF ActionRect(int action) const;
    int CardAt(QPoint position) const;
    int ActionAt(QPoint position) const;
    void Pick(int player);
    void Shift(int direction);
    void ToggleConnection(int player);
    void RunAction(int action);
    void Apply(std::initializer_list<int> players);

    Core::HID::HIDCore& hid_core;
    int selected = 0;      // Card with the focus.
    int action = -1;       // >= 0 while focus is on the buttons below.
    int picked = -1;       // Card waiting for a second pick to swap with.
    int focus_player = -1; // Pointer that moved the focus last, for the highlight colour.
    bool editable = true;
};

} // namespace Channel
