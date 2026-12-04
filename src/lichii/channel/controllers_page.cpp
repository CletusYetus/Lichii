// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "common/param_package.h"
#include "common/settings.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "lichii/channel/channel_theme.h"
#include "lichii/channel/controllers_page.h"
#include "lichii/channel/players.h"
#include "lichii/spotlight/theme.h"

namespace Channel {

namespace {

constexpr int Columns = 4;

QString TypeName(Settings::ControllerType type) {
    switch (type) {
    case Settings::ControllerType::ProController:
        return ControllersPage::tr("Pro Controller");
    case Settings::ControllerType::DualJoyconDetached:
        return ControllersPage::tr("Dual Joycons");
    case Settings::ControllerType::LeftJoycon:
        return ControllersPage::tr("Left Joycon");
    case Settings::ControllerType::RightJoycon:
        return ControllersPage::tr("Right Joycon");
    case Settings::ControllerType::Handheld:
        return ControllersPage::tr("Handheld");
    case Settings::ControllerType::GameCube:
        return ControllersPage::tr("GameCube Controller");
    default:
        return ControllersPage::tr("Controller");
    }
}

QString DeviceName(const Settings::PlayerInput& player) {
    const Common::ParamPackage param(player.buttons[Settings::NativeButton::A]);
    const std::string engine = param.Get("engine", "");
    if (engine.empty()) {
        return ControllersPage::tr("No device");
    }
    if (engine == "keyboard") {
        return ControllersPage::tr("Keyboard");
    }
    if (engine == "sdl") {
        return ControllersPage::tr("Gamepad");
    }
    if (engine == "cemuhookudp") {
        return ControllersPage::tr("Motion server");
    }
    return QString::fromStdString(engine);
}

bool HasMotion(const Settings::PlayerInput& player) {
    return !player.motions[Settings::NativeMotion::MotionLeft].empty() ||
           !player.motions[Settings::NativeMotion::MotionRight].empty();
}

// A simple pad outline: one rounded body, or two halves for a split pair.
void PaintPad(QPainter& p, const QRectF& area, Settings::ControllerType type, const QColor& ink) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, std::max(2.0, area.width() / 60)));
    p.setBrush(Qt::NoBrush);
    const qreal w = area.width();
    const qreal h = area.height();
    const auto stick = [&](QPointF c) { p.drawEllipse(c, w * 0.06, w * 0.06); };
    const auto buttons = [&](QPointF c) {
        const qreal s = w * 0.035;
        for (const QPointF d : {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)}) {
            p.drawEllipse(c + d * s * 1.6, s * 0.7, s * 0.7);
        }
    };
    switch (type) {
    case Settings::ControllerType::DualJoyconDetached:
    case Settings::ControllerType::LeftJoycon:
    case Settings::ControllerType::RightJoycon: {
        const qreal half = w * 0.22;
        const bool left = type != Settings::ControllerType::RightJoycon;
        const bool right = type != Settings::ControllerType::LeftJoycon;
        if (left) {
            const QRectF r(area.center().x() - half - w * 0.03, area.top() + h * 0.08, half, h * 0.84);
            p.drawRoundedRect(r, half * 0.5, half * 0.5);
            stick(QPointF(r.center().x(), r.top() + r.height() * 0.3));
        }
        if (right) {
            const QRectF r(area.center().x() + w * 0.03, area.top() + h * 0.08, half, h * 0.84);
            p.drawRoundedRect(r, half * 0.5, half * 0.5);
            buttons(QPointF(r.center().x(), r.top() + r.height() * 0.3));
        }
        break;
    }
    case Settings::ControllerType::Handheld: {
        const QRectF body(area.left() + w * 0.08, area.top() + h * 0.2, w * 0.84, h * 0.6);
        p.drawRoundedRect(body, h * 0.12, h * 0.12);
        p.drawRect(QRectF(body.left() + w * 0.2, body.top() + h * 0.08, w * 0.44, body.height() - h * 0.16));
        stick(QPointF(body.left() + w * 0.1, body.top() + body.height() * 0.35));
        buttons(QPointF(body.right() - w * 0.1, body.top() + body.height() * 0.35));
        break;
    }
    default: {
        QPainterPath path;
        const QRectF body(area.left() + w * 0.12, area.top() + h * 0.2, w * 0.76, h * 0.5);
        path.addRoundedRect(body, h * 0.2, h * 0.2);
        path.addEllipse(QRectF(body.left() - w * 0.02, body.center().y() - h * 0.05, w * 0.22, h * 0.42));
        path.addEllipse(QRectF(body.right() - w * 0.2, body.center().y() - h * 0.05, w * 0.22, h * 0.42));
        p.drawPath(path.simplified());
        stick(QPointF(body.left() + w * 0.16, body.top() + h * 0.18));
        stick(QPointF(body.right() - w * 0.26, body.bottom() - h * 0.04));
        buttons(QPointF(body.right() - w * 0.12, body.top() + h * 0.18));
        break;
    }
    }
    p.restore();
}

} // namespace

ControllersPage::ControllersPage(Core::HID::HIDCore& hid_core_, QWidget* parent)
    : QWidget(parent), hid_core(hid_core_) {
    setObjectName(QStringLiteral("channelControllers"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

void ControllersPage::SetEditable(bool editable_) {
    editable = editable_;
    if (!editable) {
        picked = -1;
    }
    update();
}

QRectF ControllersPage::CardRect(int player) const {
    const qreal margin = std::max(32.0, width() * 0.05);
    const qreal gap = std::max(14.0, width() * 0.015);
    const qreal top = 110;
    const qreal bottom = height() - 150;
    const qreal card_w = (width() - 2 * margin - gap * (Columns - 1)) / Columns;
    const qreal card_h = std::min(card_w * 1.05, (bottom - top - gap) / 2);
    const qreal used = card_h * 2 + gap;
    const qreal y0 = top + (bottom - top - used) / 2;
    const int col = player % Columns;
    const int row = player / Columns;
    return QRectF(margin + col * (card_w + gap), y0 + row * (card_h + gap), card_w, card_h);
}

QRectF ControllersPage::ActionRect(int index) const {
    const int count = static_cast<int>(Action::Count);
    const qreal w = std::clamp(width() * 0.17, 160.0, 280.0);
    const qreal h = 60;
    const qreal gap = 18;
    const qreal total = w * count + gap * (count - 1);
    return QRectF((width() - total) / 2 + index * (w + gap), height() - h - 48, w, h);
}

int ControllersPage::CardAt(QPoint position) const {
    for (int i = 0; i < Players::MaxPlayers; ++i) {
        if (CardRect(i).contains(position)) {
            return i;
        }
    }
    return -1;
}

int ControllersPage::ActionAt(QPoint position) const {
    for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
        if (ActionRect(i).contains(position)) {
            return i;
        }
    }
    return -1;
}

void ControllersPage::Apply(std::initializer_list<int> players) {
    for (const int index : players) {
        if (auto* controller = hid_core.GetEmulatedControllerByIndex(static_cast<std::size_t>(index))) {
            controller->ReloadFromSettings();
        }
    }
    emit Changed();
    update();
}

void ControllersPage::Pick(int player) {
    if (!editable || player < 0) {
        return;
    }
    if (picked < 0) {
        picked = player;
    } else if (picked == player) {
        picked = -1;
    } else {
        auto& players = Settings::values.players.GetValue();
        const int from = picked;
        picked = -1;
        if (Players::Swap(players, from, player)) {
            Apply({from, player});
        }
    }
    update();
}

void ControllersPage::Shift(int direction) {
    if (!editable) {
        return;
    }
    auto& players = Settings::values.players.GetValue();
    const int from = selected;
    const int to = Players::Shift(players, from, direction);
    if (to != from) {
        selected = to;
        if (picked == from) {
            picked = to;
        }
        Apply({from, to});
    }
}

void ControllersPage::ToggleConnection(int player) {
    if (!editable || player < 0) {
        return;
    }
    auto& players = Settings::values.players.GetValue();
    if (!Players::Disconnect(players, player)) {
        players[static_cast<std::size_t>(player)].connected = true;
    }
    Apply({player});
}

void ControllersPage::RunAction(int index) {
    switch (static_cast<Action>(index)) {
    case Action::Connection:
        ToggleConnection(selected);
        break;
    case Action::Settings:
        emit InputSettingsRequested();
        break;
    case Action::Done:
        emit Closed();
        break;
    case Action::Count:
        break;
    }
}

void ControllersPage::keyPressEvent(QKeyEvent* event) {
    focus_player = -1;
    const int count = static_cast<int>(Action::Count);
    switch (event->key()) {
    case Qt::Key_Left:
        if (action >= 0) {
            action = std::max(0, action - 1);
        } else if (selected % Columns > 0) {
            --selected;
        }
        break;
    case Qt::Key_Right:
        if (action >= 0) {
            action = std::min(count - 1, action + 1);
        } else if (selected % Columns < Columns - 1) {
            ++selected;
        }
        break;
    case Qt::Key_Up:
        if (action >= 0) {
            action = -1;
        } else if (selected >= Columns) {
            selected -= Columns;
        }
        break;
    case Qt::Key_Down:
        if (selected < Columns && action < 0) {
            selected += Columns;
        } else {
            action = std::max(action, 0);
        }
        break;
    case Qt::Key_PageUp:
        Shift(-1);
        break;
    case Qt::Key_PageDown:
        Shift(+1);
        break;
    case Qt::Key_Delete:
        ToggleConnection(selected);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (action >= 0) {
            RunAction(action);
        } else {
            Pick(selected);
        }
        break;
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        if (picked >= 0) {
            picked = -1;
        } else {
            emit Closed();
        }
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    update();
    event->accept();
}

void ControllersPage::mouseMoveEvent(QMouseEvent* event) {
    focus_player = event->spontaneous() ? 0 : property("channelPointerPlayer").toInt();
    const QPoint pos = event->position().toPoint();
    if (const int card = CardAt(pos); card >= 0) {
        selected = card;
        action = -1;
    } else if (const int a = ActionAt(pos); a >= 0) {
        action = a;
    }
    setCursor(CardAt(pos) >= 0 || ActionAt(pos) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void ControllersPage::mousePressEvent(QMouseEvent* event) {
    const QPoint pos = event->position().toPoint();
    if (event->button() == Qt::RightButton) {
        emit Closed();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (const int card = CardAt(pos); card >= 0) {
        selected = card;
        Pick(card);
    } else if (const int a = ActionAt(pos); a >= 0) {
        RunAction(a);
    }
}

void ControllersPage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    Theme::PaintBackdrop(p, rect());

    p.setPen(Theme::Ink());
    p.setFont(Spotlight::Font(28, 750));
    p.drawText(QRectF(0, 28, width(), 40), Qt::AlignCenter, tr("Controllers"));
    p.setPen(Theme::InkSoft());
    p.setFont(Spotlight::Font(14, 550));
    const QString hint = !editable ? tr("Close the game to rearrange players.")
                         : picked >= 0
                             ? tr("Now pick the player to swap with Player %1.").arg(picked + 1)
                             : tr("Pick a player, then another, to swap them. L and R move the "
                                  "selected player.");
    p.drawText(QRectF(0, 68, width(), 24), Qt::AlignCenter, hint);

    const auto& players = Settings::values.players.GetValue();
    for (int i = 0; i < Players::MaxPlayers; ++i) {
        const auto& player = players[static_cast<std::size_t>(i)];
        const QColor color = Theme::PlayerColor(i);
        const bool focus = action < 0 && i == selected;
        const bool is_picked = i == picked;
        QRectF r = CardRect(i);
        if (focus) {
            r.adjust(-4, -4, 4, 4);
        }
        QColor fill = Theme::Glass();
        if (!player.connected) {
            fill.setAlpha(fill.alpha() / 2);
        }
        const QColor edge = is_picked ? Theme::Ink()
                            : focus   ? (focus_player >= 0 ? Theme::PlayerColor(focus_player)
                                                           : Theme::Highlight())
                                      : color;
        Theme::PaintGlass(p, r, 20, fill, edge, focus || is_picked ? 4.0 : 2.0);
        // Colour band with the player number.
        QPainterPath band;
        band.addRoundedRect(QRectF(r.left() + 10, r.top() + 10, r.width() - 20, 40), 12, 12);
        QColor band_color = color;
        band_color.setAlpha(player.connected ? 255 : 90);
        p.fillPath(band, band_color);
        p.setPen(Qt::white);
        p.setFont(Spotlight::Font(18, 800));
        p.drawText(QRectF(r.left() + 22, r.top() + 10, r.width() - 44, 40),
                   Qt::AlignLeft | Qt::AlignVCenter, tr("Player %1").arg(i + 1));
        if (is_picked) {
            p.drawText(QRectF(r.left() + 22, r.top() + 10, r.width() - 44, 40),
                       Qt::AlignRight | Qt::AlignVCenter, tr("Swap"));
        }
        // Controller outline.
        const QRectF pad(r.left() + r.width() * 0.15, r.top() + 58, r.width() * 0.7,
                         r.height() * 0.42);
        PaintPad(p, pad, player.controller_type,
                 player.connected ? Theme::Ink() : Theme::InkSoft());
        // Name lines.
        p.setPen(player.connected ? Theme::Ink() : Theme::InkSoft());
        p.setFont(Spotlight::Font(15, 700));
        const QRectF line1(r.left() + 14, pad.bottom() + 8, r.width() - 28, 22);
        p.drawText(line1, Qt::AlignCenter,
                   player.connected ? TypeName(player.controller_type) : tr("Not connected"));
        p.setPen(Theme::InkSoft());
        p.setFont(Spotlight::Font(13, 550));
        const QString detail =
            player.connected ? tr("%1 · pointer by %2")
                                   .arg(DeviceName(player),
                                        HasMotion(player) ? tr("gyro") : tr("stick"))
                             : QString{};
        p.drawText(QRectF(r.left() + 14, line1.bottom() + 2, r.width() - 28, 20), Qt::AlignCenter,
                   p.fontMetrics().elidedText(detail, Qt::ElideRight,
                                              static_cast<int>(r.width() - 28)));
    }

    const auto& selected_player = players[static_cast<std::size_t>(selected)];
    for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
        const QRectF r = ActionRect(i);
        const bool focus = i == action;
        const bool enabled = editable || static_cast<Action>(i) != Action::Connection;
        Theme::PaintGlass(p, r, r.height() / 2, Theme::Glass(),
                          focus ? (focus_player >= 0 ? Theme::PlayerColor(focus_player)
                                                     : Theme::Highlight())
                                : Theme::GlassEdge(),
                          focus ? 3.0 : 1.5);
        QString label;
        switch (static_cast<Action>(i)) {
        case Action::Connection:
            label = selected_player.connected ? tr("Disconnect P%1").arg(selected + 1)
                                              : tr("Connect P%1").arg(selected + 1);
            break;
        case Action::Settings:
            label = tr("Input settings");
            break;
        case Action::Done:
            label = tr("Done");
            break;
        case Action::Count:
            break;
        }
        p.setPen(enabled ? Theme::Ink() : Theme::InkSoft());
        p.setFont(Spotlight::Font(16, 700));
        p.drawText(r, Qt::AlignCenter, label);
    }
}

} // namespace Channel
