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
#include "lichii/channel/sounds.h"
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

bool IsKeyboard(const Settings::PlayerInput& player) {
    const Common::ParamPackage param(player.buttons[Settings::NativeButton::A]);
    return param.Get("engine", "") == "keyboard";
}

// Outline drawings of each kind of controller, and of a keyboard: strokes only, no fill, so every
// kind reads by its shape.
void PaintDevice(QPainter& p, const QRectF& area, Settings::ControllerType type, bool keyboard,
                 const QColor& ink) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = area.width();
    const qreal h = area.height();
    const qreal stroke = std::max(2.0, w / 70);
    p.setPen(QPen(ink, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const QPointF c = area.center();
    const auto stick = [&](QPointF at, qreal r) {
        p.drawEllipse(at, r, r);
        p.drawEllipse(at, r * 0.45, r * 0.45);
    };
    const auto face = [&](QPointF at, qreal s) {
        for (const QPointF d : {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)}) {
            p.drawEllipse(at + d * s * 1.7, s * 0.75, s * 0.75);
        }
    };
    const auto dpad = [&](QPointF at, qreal s) {
        QPainterPath cross;
        cross.addRect(QRectF(at.x() - s * 0.5, at.y() - s * 1.5, s, s * 3));
        cross.addRect(QRectF(at.x() - s * 1.5, at.y() - s * 0.5, s * 3, s));
        p.drawPath(cross.simplified());
    };
    // One half of a split pair: a tall rounded bar, rounder on its outer side.
    const auto half = [&](const QRectF& r, bool left_half) {
        QPainterPath path;
        const qreal round = r.width() * 0.9;
        if (left_half) {
            path.moveTo(r.right(), r.top());
            path.lineTo(r.left() + round / 2, r.top());
            path.arcTo(QRectF(r.left(), r.top(), round, round), 90, 90);
            path.lineTo(r.left(), r.bottom() - round / 2);
            path.arcTo(QRectF(r.left(), r.bottom() - round, round, round), 180, 90);
            path.lineTo(r.right(), r.bottom());
            path.closeSubpath();
            p.drawPath(path);
            stick(QPointF(r.center().x(), r.top() + r.height() * 0.3), r.width() * 0.24);
            face(QPointF(r.center().x(), r.top() + r.height() * 0.62), r.width() * 0.1);
        } else {
            path.moveTo(r.left(), r.top());
            path.lineTo(r.right() - round / 2, r.top());
            path.arcTo(QRectF(r.right() - round, r.top(), round, round), 90, -90);
            path.lineTo(r.right(), r.bottom() - round / 2);
            path.arcTo(QRectF(r.right() - round, r.bottom() - round, round, round), 0, -90);
            path.lineTo(r.left(), r.bottom());
            path.closeSubpath();
            p.drawPath(path);
            face(QPointF(r.center().x(), r.top() + r.height() * 0.3), r.width() * 0.1);
            stick(QPointF(r.center().x(), r.top() + r.height() * 0.62), r.width() * 0.24);
        }
    };

    if (keyboard) {
        // A keyboard: a wide frame with rows of keys and a space bar.
        const QRectF body(area.left() + w * 0.04, c.y() - h * 0.3, w * 0.92, h * 0.6);
        p.drawRoundedRect(body, h * 0.06, h * 0.06);
        const qreal key = body.width() / 12.5;
        const qreal pad = key * 0.45;
        for (int row = 0; row < 3; ++row) {
            const int keys = 11 - row;
            const qreal x0 = body.left() + pad + row * key * 0.35;
            for (int k = 0; k < keys; ++k) {
                p.drawRoundedRect(QRectF(x0 + k * key * 1.05, body.top() + pad + row * key * 1.05,
                                         key * 0.85, key * 0.85),
                                  key * 0.15, key * 0.15);
            }
        }
        p.drawRoundedRect(QRectF(body.left() + body.width() * 0.28,
                                 body.top() + pad + 3 * key * 1.05, body.width() * 0.44, key * 0.85),
                          key * 0.15, key * 0.15);
        p.restore();
        return;
    }

    switch (type) {
    case Settings::ControllerType::DualJoyconDetached: {
        const qreal hw = w * 0.2;
        const qreal hh = h * 0.86;
        half(QRectF(c.x() - hw - w * 0.06, c.y() - hh / 2, hw, hh), true);
        half(QRectF(c.x() + w * 0.06, c.y() - hh / 2, hw, hh), false);
        break;
    }
    case Settings::ControllerType::LeftJoycon:
    case Settings::ControllerType::RightJoycon: {
        // A single half held sideways.
        const bool left = type == Settings::ControllerType::LeftJoycon;
        p.translate(c);
        p.rotate(left ? -90 : 90);
        const qreal hw = h * 0.42;
        const qreal hh = w * 0.62;
        half(QRectF(-hw / 2, -hh / 2, hw, hh), left);
        break;
    }
    case Settings::ControllerType::Handheld: {
        // Both halves on a screen.
        const qreal bh = h * 0.62;
        const qreal side = w * 0.14;
        const QRectF screen(c.x() - w * 0.3, c.y() - bh / 2, w * 0.6, bh);
        p.drawRect(screen);
        p.drawRect(screen.adjusted(w * 0.03, w * 0.03, -w * 0.03, -w * 0.03));
        half(QRectF(screen.left() - side, screen.top(), side, bh), true);
        half(QRectF(screen.right(), screen.top(), side, bh), false);
        break;
    }
    case Settings::ControllerType::GameCube: {
        // Round grips, a big main button with smaller ones around it, a small second stick.
        QPainterPath path;
        const QRectF body(c.x() - w * 0.34, c.y() - h * 0.32, w * 0.68, h * 0.46);
        path.addRoundedRect(body, h * 0.22, h * 0.22);
        path.addEllipse(QRectF(body.left() - w * 0.04, body.center().y() - h * 0.04, w * 0.24,
                               h * 0.5));
        path.addEllipse(QRectF(body.right() - w * 0.2, body.center().y() - h * 0.04, w * 0.24,
                               h * 0.5));
        p.drawPath(path.simplified());
        stick(QPointF(body.left() + w * 0.13, body.top() + h * 0.15), w * 0.065);
        const QPointF main(body.right() - w * 0.14, body.top() + h * 0.16);
        p.drawEllipse(main, w * 0.045, w * 0.045);
        p.drawEllipse(main + QPointF(-w * 0.075, h * 0.07), w * 0.022, w * 0.022);
        p.drawEllipse(main + QPointF(w * 0.06, -h * 0.07), w * 0.025, w * 0.02);
        p.drawEllipse(main + QPointF(-w * 0.02, -h * 0.1), w * 0.025, w * 0.02);
        p.drawEllipse(QPointF(body.right() - w * 0.22, body.bottom() - h * 0.02), w * 0.04,
                      w * 0.04);
        dpad(QPointF(body.left() + w * 0.22, body.bottom() - h * 0.02), w * 0.022);
        break;
    }
    case Settings::ControllerType::ProController: {
        // A wide body with long grips, offset sticks and a cross pad.
        QPainterPath path;
        const QRectF body(c.x() - w * 0.36, c.y() - h * 0.3, w * 0.72, h * 0.44);
        path.addRoundedRect(body, h * 0.16, h * 0.16);
        QPainterPath grips;
        grips.moveTo(body.left() + w * 0.04, body.bottom() - h * 0.06);
        grips.quadTo(body.left() - w * 0.04, body.bottom() + h * 0.3, body.left() + w * 0.1,
                     body.bottom() + h * 0.32);
        grips.quadTo(body.left() + w * 0.2, body.bottom() + h * 0.3, body.left() + w * 0.26,
                     body.bottom() - h * 0.02);
        grips.moveTo(body.right() - w * 0.04, body.bottom() - h * 0.06);
        grips.quadTo(body.right() + w * 0.04, body.bottom() + h * 0.3, body.right() - w * 0.1,
                     body.bottom() + h * 0.32);
        grips.quadTo(body.right() - w * 0.2, body.bottom() + h * 0.3, body.right() - w * 0.26,
                     body.bottom() - h * 0.02);
        p.drawPath(path);
        p.drawPath(grips);
        stick(QPointF(body.left() + w * 0.13, body.top() + h * 0.15), w * 0.055);
        dpad(QPointF(body.left() + w * 0.25, body.bottom() - h * 0.1), w * 0.02);
        stick(QPointF(body.right() - w * 0.25, body.bottom() - h * 0.1), w * 0.05);
        face(QPointF(body.right() - w * 0.12, body.top() + h * 0.15), w * 0.022);
        break;
    }
    default: {
        // Any other gamepad: a compact body with two sticks side by side.
        QPainterPath path;
        const QRectF body(c.x() - w * 0.3, c.y() - h * 0.26, w * 0.6, h * 0.42);
        path.addRoundedRect(body, h * 0.2, h * 0.2);
        path.addEllipse(QRectF(body.left() - w * 0.05, body.center().y() - h * 0.06, w * 0.2,
                               h * 0.42));
        path.addEllipse(QRectF(body.right() - w * 0.15, body.center().y() - h * 0.06, w * 0.2,
                               h * 0.42));
        p.drawPath(path.simplified());
        dpad(QPointF(body.left() + w * 0.1, body.top() + h * 0.14), w * 0.02);
        face(QPointF(body.right() - w * 0.1, body.top() + h * 0.14), w * 0.02);
        stick(QPointF(body.left() + w * 0.2, body.bottom() - h * 0.06), w * 0.045);
        stick(QPointF(body.right() - w * 0.2, body.bottom() - h * 0.06), w * 0.045);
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
    Sounds::Click();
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
    Sounds::Click();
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

bool ControllersPage::event(QEvent* event) {
    // Escape closes this page rather than leaving full screen.
    if (event->type() == QEvent::ShortcutOverride &&
        static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void ControllersPage::keyPressEvent(QKeyEvent* event) {
    focus_player = -1;
    const int count = static_cast<int>(Action::Count);
    const int before = selected * 8 + action;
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
    if (selected * 8 + action != before) {
        Sounds::Hover();
    }
    update();
    event->accept();
}

void ControllersPage::mouseMoveEvent(QMouseEvent* event) {
    focus_player = event->spontaneous() ? 0 : property("channelPointerPlayer").toInt();
    const QPoint pos = event->position().toPoint();
    const int before = selected * 8 + action;
    if (const int card = CardAt(pos); card >= 0) {
        selected = card;
        action = -1;
    } else if (const int a = ActionAt(pos); a >= 0) {
        action = a;
    }
    if (selected * 8 + action != before) {
        Sounds::Hover();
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
    const QColor focus_color =
        focus_player >= 0 ? Theme::PlayerColor(focus_player) : Theme::Focus();
    for (int i = 0; i < Players::MaxPlayers; ++i) {
        const auto& player = players[static_cast<std::size_t>(i)];
        const bool active = player.connected;
        const QColor color = Theme::PlayerColor(i);
        const bool focus = action < 0 && i == selected;
        const bool is_picked = i == picked;
        QRectF r = CardRect(i);
        if (focus) {
            r.adjust(-4, -4, 4, 4);
        }
        // Players without a controller stay as soft grey boxes; active ones carry their colour.
        QColor fill = Theme::Glass();
        QColor edge = active ? color : Theme::GlassEdge();
        if (!active) {
            fill = Theme::Light() ? QColor(0xe6, 0xea, 0xf0, 210) : QColor(0x30, 0x33, 0x3a, 150);
        }
        if (is_picked) {
            edge = Theme::Ink();
        } else if (focus) {
            edge = focus_color;
        }
        Theme::PaintGlass(p, r, 20, fill, edge, focus || is_picked ? 4.0 : active ? 2.5 : 1.2);

        p.setPen(active ? color : Theme::InkSoft());
        p.setFont(Spotlight::Font(18, 800));
        const QRectF title(r.left() + 20, r.top() + 12, r.width() - 40, 34);
        p.drawText(title, Qt::AlignLeft | Qt::AlignVCenter, tr("Player %1").arg(i + 1));
        if (is_picked) {
            p.setPen(Theme::Ink());
            p.drawText(title, Qt::AlignRight | Qt::AlignVCenter, tr("Swap"));
        }
        const QRectF pad(r.left() + r.width() * 0.12, r.top() + 54, r.width() * 0.76,
                         r.height() * 0.44);
        if (!active) {
            // No outline for a free slot, only a quiet note.
            p.setPen(Theme::InkSoft());
            p.setFont(Spotlight::Font(14, 600));
            p.drawText(pad, Qt::AlignCenter, tr("No controller"));
            continue;
        }
        PaintDevice(p, pad, player.controller_type, IsKeyboard(player), Theme::Ink());
        p.setPen(Theme::Ink());
        p.setFont(Spotlight::Font(15, 700));
        const QRectF line1(r.left() + 14, pad.bottom() + 8, r.width() - 28, 22);
        p.drawText(line1, Qt::AlignCenter,
                   IsKeyboard(player) ? tr("Keyboard") : TypeName(player.controller_type));
        p.setPen(Theme::InkSoft());
        p.setFont(Spotlight::Font(13, 550));
        const QString detail = tr("%1 · pointer by %2")
                                   .arg(DeviceName(player),
                                        HasMotion(player) ? tr("gyro") : tr("stick"));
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
                          focus ? focus_color : Theme::GlassEdge(), focus ? 4.0 : 1.5);
        QString label;
        switch (static_cast<Action>(i)) {
        case Action::Connection:
            label = selected_player.connected ? tr("Disconnect P%1").arg(selected + 1)
                                              : tr("Connect P%1").arg(selected + 1);
            break;
        case Action::Settings:
            label = tr("Button mapping");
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
