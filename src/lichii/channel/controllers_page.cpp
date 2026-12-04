// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "common/input.h"
#include "common/param_package.h"
#include "common/settings.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "input_common/main.h"
#include "lichii/channel/canvas.h"
#include "lichii/channel/pad_reader.h"
#include "qt_common/config/qt_config.h"
#include "lichii/channel/channel_art.h"
#include "lichii/channel/channel_theme.h"
#include "lichii/channel/controllers_page.h"
#include "lichii/channel/players.h"
#include "lichii/channel/sounds.h"
#include "lichii/spotlight/theme.h"

namespace Channel {

namespace {

constexpr int Columns = 4;
constexpr qint64 JoinRumbleMs = 450;
constexpr qint64 ResendMs = 400;

constexpr Common::Input::VibrationStatus StrongVibration{
    .low_amplitude = 0.9f,
    .low_frequency = 160.0f,
    .high_amplitude = 0.9f,
    .high_frequency = 320.0f,
    .type = Common::Input::VibrationAmplificationType::Linear,
};
constexpr Common::Input::VibrationStatus StopVibration{
    .low_amplitude = 0.0f,
    .low_frequency = 160.0f,
    .high_amplitude = 0.0f,
    .high_frequency = 320.0f,
    .type = Common::Input::VibrationAmplificationType::Linear,
};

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

ControllersPage::ControllersPage(Core::HID::HIDCore& hid_core_, InputCommon::InputSubsystem* input_,
                                 QWidget* parent)
    : QWidget(parent), hid_core(hid_core_), input(input_),
      pads(std::make_unique<PadReader>(input_)) {
    setObjectName(QStringLiteral("channelControllers"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    // Tells the pointer layer that controllers pressing a button here join rather than click.
    setProperty("channelJoining", true);
    clock.start();
    // The press that opened this page doesn't also act on it.
    quiet_until = 400;
    pads->Refresh();
    pad_timer.setInterval(16);
    connect(&pad_timer, &QTimer::timeout, this, &ControllersPage::PollPads);
    pad_timer.start();
    connect(&Art::Player::Instance(), &Art::Player::FrameChanged, this,
            qOverload<>(&QWidget::update));
}

ControllersPage::~ControllersPage() {
    for (auto& [device, rumble] : rumbles) {
        if (rumble.device) {
            rumble.device->SetVibration(StopVibration);
        }
    }
}

void ControllersPage::SetEditable(bool editable_) {
    editable = editable_;
    setProperty("channelJoining", editable);
    if (!editable) {
        picked = -1;
    }
    update();
}

QRectF ControllersPage::CardRect(int player) const {
    const qreal margin = std::max(32.0, Canvas::Width(this) * 0.05);
    const qreal gap = std::max(14.0, Canvas::Width(this) * 0.015);
    const qreal top = 110;
    const qreal bottom = Canvas::Height(this) - 150;
    const qreal card_w = (Canvas::Width(this) - 2 * margin - gap * (Columns - 1)) / Columns;
    const qreal card_h = std::min(card_w * 1.05, (bottom - top - gap) / 2);
    const qreal used = card_h * 2 + gap;
    const qreal y0 = top + (bottom - top - used) / 2;
    const int col = player % Columns;
    const int row = player / Columns;
    return QRectF(margin + col * (card_w + gap), y0 + row * (card_h + gap), card_w, card_h);
}

QRectF ControllersPage::ActionRect(int index) const {
    const int count = static_cast<int>(Action::Count);
    const qreal gap = 16;
    const qreal w = std::clamp((Canvas::Width(this) - 64.0 - gap * (count - 1)) / count, 120.0, 250.0);
    const qreal h = 60;
    const qreal total = w * count + gap * (count - 1);
    return QRectF((Canvas::Width(this) - total) / 2 + index * (w + gap), Canvas::Height(this) - h - 48, w, h);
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
            if (finding_player == from || finding_player == player) {
                finding_player = finding_player == from ? player : from;
            }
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
        if (finding_player == from || finding_player == to) {
            finding_player = finding_player == from ? to : from;
        }
        Apply({from, to});
    }
}

void ControllersPage::ToggleConnection(int player) {
    if (!editable || player < 0) {
        return;
    }
    auto& players = Settings::values.players.GetValue();
    if (Players::Disconnect(players, player)) {
        if (finding_player == player) {
            StopFind();
        }
    } else {
        // Connect brings back the player's own controller when it is plugged in; otherwise the
        // player becomes the keyboard, so Connect always gives the game something to read.
        const std::string device = DeviceOf(player);
        bool plugged_in = false;
        if (!device.empty()) {
            const Common::ParamPackage wanted(device);
            for (const auto& pad : pads->Snapshot()) {
                if (pad.guid == wanted.Get("guid", "") && pad.port == wanted.Get("port", 0)) {
                    plugged_in = true;
                    break;
                }
            }
        }
        if (plugged_in) {
            players[static_cast<std::size_t>(player)].connected = true;
            StartRumble(device, JoinRumbleMs);
        } else {
            MapKeyboard(player);
        }
    }
    Apply({player});
}

std::string ControllersPage::DeviceOf(int player) {
    if (player < 0 || player >= Players::MaxPlayers) {
        return {};
    }
    const auto& setting = Settings::values.players.GetValue()[static_cast<std::size_t>(player)];
    const Common::ParamPackage param(setting.buttons[Settings::NativeButton::A]);
    const std::string engine = param.Get("engine", "");
    if (engine != "sdl" && engine != "joycon") {
        return {};
    }
    Common::ParamPackage device;
    device.Set("engine", engine);
    device.Set("guid", param.Get("guid", ""));
    device.Set("port", param.Get("port", 0));
    return device.Serialize();
}

void ControllersPage::StartRumble(const std::string& device_params, qint64 duration) {
    const Common::ParamPackage source(device_params);
    Common::ParamPackage params;
    params.Set("engine", source.Get("engine", ""));
    params.Set("guid", source.Get("guid", ""));
    params.Set("port", source.Get("port", 0));
    params.Set("output", true);
    const std::string key = params.Serialize();
    auto& rumble = rumbles[key];
    if (!rumble.device) {
        rumble.device = Common::Input::CreateOutputDevice(params);
    }
    if (!rumble.device) {
        rumbles.erase(key);
        return;
    }
    const qint64 now = clock.elapsed();
    // A search keeps going; a short buzz never cuts a search short.
    if (duration < 0 || rumble.until < 0) {
        rumble.until = -1;
    } else {
        rumble.until = std::max(rumble.until, now + duration);
    }
    rumble.resend = now + ResendMs;
    rumble.device->SetVibration(StrongVibration);
}

void ControllersPage::StopRumble(const std::string& device_params) {
    const Common::ParamPackage source(device_params);
    Common::ParamPackage params;
    params.Set("engine", source.Get("engine", ""));
    params.Set("guid", source.Get("guid", ""));
    params.Set("port", source.Get("port", 0));
    params.Set("output", true);
    if (const auto it = rumbles.find(params.Serialize()); it != rumbles.end()) {
        if (it->second.device) {
            it->second.device->SetVibration(StopVibration);
        }
        rumbles.erase(it);
    }
}

void ControllersPage::ToggleFind() {
    if (!finding.empty()) {
        StopFind();
        return;
    }
    const std::string device = DeviceOf(selected);
    if (device.empty() ||
        !Settings::values.players.GetValue()[static_cast<std::size_t>(selected)].connected) {
        return;
    }
    finding = device;
    finding_player = selected;
    StartRumble(device, -1);
    update();
}

void ControllersPage::StopFind() {
    if (finding.empty()) {
        return;
    }
    StopRumble(finding);
    finding.clear();
    finding_player = -1;
    update();
}

bool ControllersPage::MapPad(int slot, const std::string& device_params,
                             InputCommon::InputSubsystem* input) {
    if (input == nullptr || slot < 0 || slot >= Players::MaxPlayers) {
        return false;
    }
    const Common::ParamPackage device(device_params);
    const auto buttons = input->GetButtonMappingForDevice(device);
    if (buttons.empty()) {
        return false;
    }
    const auto analogs = input->GetAnalogMappingForDevice(device);
    const auto motions = input->GetMotionMappingForDevice(device);
    auto& player = Settings::values.players.GetValue()[static_cast<std::size_t>(slot)];
    for (int i = 0; i < Settings::NativeButton::NumButtons; ++i) {
        const auto it = buttons.find(static_cast<Settings::NativeButton::Values>(i));
        player.buttons[static_cast<std::size_t>(i)] =
            it == buttons.end() ? std::string{} : it->second.Serialize();
    }
    for (int i = 0; i < Settings::NativeAnalog::NumAnalogs; ++i) {
        const auto it = analogs.find(static_cast<Settings::NativeAnalog::Values>(i));
        player.analogs[static_cast<std::size_t>(i)] =
            it == analogs.end() ? std::string{} : it->second.Serialize();
    }
    for (int i = 0; i < Settings::NativeMotion::NumMotions; ++i) {
        const auto it = motions.find(static_cast<Settings::NativeMotion::Values>(i));
        player.motions[static_cast<std::size_t>(i)] =
            it == motions.end() ? std::string{} : it->second.Serialize();
    }
    if (player.controller_type == Settings::ControllerType::Handheld ||
        player.controller_type == Settings::ControllerType::GameCube) {
        player.controller_type = Settings::ControllerType::ProController;
    }
    player.connected = true;
    return true;
}

void ControllersPage::MapKeyboard(int slot) {
    if (slot < 0 || slot >= Players::MaxPlayers) {
        return;
    }
    auto& player = Settings::values.players.GetValue()[static_cast<std::size_t>(slot)];
    if (!IsKeyboard(player)) {
        for (int i = 0; i < Settings::NativeButton::NumButtons; ++i) {
            player.buttons[static_cast<std::size_t>(i)] = InputCommon::GenerateKeyboardParam(
                QtConfig::default_buttons[static_cast<std::size_t>(i)]);
        }
        for (int i = 0; i < Settings::NativeAnalog::NumAnalogs; ++i) {
            const auto& keys = QtConfig::default_analogs[static_cast<std::size_t>(i)];
            player.analogs[static_cast<std::size_t>(i)] = InputCommon::GenerateAnalogParamFromKeys(
                keys[0], keys[1], keys[2], keys[3],
                QtConfig::default_stick_mod[static_cast<std::size_t>(i)], 0.5f);
        }
        for (int i = 0; i < Settings::NativeMotion::NumMotions; ++i) {
            player.motions[static_cast<std::size_t>(i)] = InputCommon::GenerateKeyboardParam(
                QtConfig::default_motions[static_cast<std::size_t>(i)]);
        }
        if (player.controller_type == Settings::ControllerType::GameCube) {
            player.controller_type = Settings::ControllerType::ProController;
        }
    }
    // A player that already uses the keyboard keeps the keys set in Settings > Controls.
    player.connected = true;
}

void ControllersPage::Join(const std::string& device_params) {
    if (!editable || input == nullptr) {
        return;
    }
    // Player 1 goes to the first controller when it has none or only the keyboard; later ones take
    // the first free player, and the keyboard's place only when every player is taken.
    auto& players = Settings::values.players.GetValue();
    int slot = -1;
    if (!players[0].connected || IsKeyboard(players[0])) {
        slot = 0;
    }
    for (int i = 0; slot < 0 && i < Players::MaxPlayers; ++i) {
        if (!players[static_cast<std::size_t>(i)].connected) {
            slot = i;
        }
    }
    for (int i = 0; slot < 0 && i < Players::MaxPlayers; ++i) {
        if (IsKeyboard(players[static_cast<std::size_t>(i)])) {
            slot = i;
        }
    }
    if (slot < 0 || !MapPad(slot, device_params, input)) {
        return;
    }
    picked = -1;
    selected = slot;
    action = -1;
    quiet_until = clock.elapsed() + 450;
    Sounds::Click();
    Apply({slot});
    StartRumble(device_params, JoinRumbleMs);
}

void ControllersPage::ConnectKeyboard(int player_index) {
    if (!editable || player_index < 0 || player_index >= Players::MaxPlayers) {
        return;
    }
    MapKeyboard(player_index);
    Sounds::Click();
    Apply({player_index});
}

void ControllersPage::PollPads() {
    const qint64 now = clock.elapsed();
    if (++pad_refresh_ticks >= 60) {
        pad_refresh_ticks = 0;
        pads->Refresh();
    }

    // Rumbles: sent again before the pad stops by itself, stopped when their time is up.
    for (auto it = rumbles.begin(); it != rumbles.end();) {
        Rumble& rumble = it->second;
        if (rumble.until >= 0 && now >= rumble.until) {
            rumble.device->SetVibration(StopVibration);
            it = rumbles.erase(it);
            continue;
        }
        if (now >= rumble.resend) {
            rumble.resend = now + ResendMs;
            rumble.device->SetVibration(StrongVibration);
        }
        ++it;
    }

    // A controller no connected player uses joins when it presses a button.
    const auto& players = Settings::values.players.GetValue();
    const bool allowed = editable && isVisible() && window()->isActiveWindow();
    for (const auto& pad : pads->Snapshot()) {
        const std::string key = pad.guid + '|' + std::to_string(pad.port);
        const u64 before = pad_buttons.contains(key) ? pad_buttons[key] : pad.buttons;
        pad_buttons[key] = pad.buttons;
        const u64 pressed = pad.buttons & ~before;
        if (!pads_primed || pressed == 0 || !allowed || pad.params.empty()) {
            continue;
        }
        bool used = false;
        for (const auto& player : players) {
            const Common::ParamPackage a(player.buttons[Settings::NativeButton::A]);
            const std::string engine = a.Get("engine", "");
            if (player.connected && (engine == "sdl" || engine == "joycon") &&
                a.Get("guid", "") == pad.guid && a.Get("port", 0) == pad.port) {
                used = true;
                break;
            }
        }
        if (!used) {
            Join(pad.params);
            break; // The rest are looked at next time, against the new player list.
        }
    }
    pads_primed = true;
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
    case Action::Find:
        ToggleFind();
        break;
    case Action::Done:
        StopFind();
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
    const bool activate = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
                          event->key() == Qt::Key_Space;
    if (activate && clock.elapsed() < quiet_until) {
        // The button that just joined a controller.
        event->accept();
        return;
    }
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
        } else if (event->spontaneous() && picked < 0 &&
                   !Settings::values.players.GetValue()[static_cast<std::size_t>(selected)]
                        .connected) {
            // Enter on the keyboard itself connects a free player as the keyboard.
            ConnectKeyboard(selected);
        } else {
            Pick(selected);
        }
        break;
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        if (picked >= 0) {
            picked = -1;
        } else {
            StopFind();
            emit Closed();
        }
        break;
    default:
        // Typing on the keyboard joins it like a controller press: as the selected player when
        // that one is free, else as the first free player when no one uses the keyboard yet.
        if (event->spontaneous() && editable && !event->text().trimmed().isEmpty() &&
            !event->isAutoRepeat()) {
            const auto& players = Settings::values.players.GetValue();
            int slot = -1;
            if (action < 0 && !players[static_cast<std::size_t>(selected)].connected) {
                slot = selected;
            } else if (std::none_of(players.begin(), players.begin() + Players::MaxPlayers,
                                    [](const auto& p) { return p.connected && IsKeyboard(p); })) {
                for (int i = 0; i < Players::MaxPlayers; ++i) {
                    if (!players[static_cast<std::size_t>(i)].connected) {
                        slot = i;
                        break;
                    }
                }
            }
            if (slot >= 0) {
                selected = slot;
                action = -1;
                ConnectKeyboard(slot);
                event->accept();
                return;
            }
        }
        QWidget::keyPressEvent(event);
        return;
    }
    if (selected * 8 + action != before) {
        Sounds::Hover();
    }
    update();
    event->accept();
}

void ControllersPage::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    hover_card = -1;
    hover_action = -1;
    update();
}

void ControllersPage::mouseMoveEvent(QMouseEvent* event) {
    // Hovering only lights a card or button up; clicking (or the buttons) selects it.
    focus_player = event->spontaneous() ? 0 : property("channelPointerPlayer").toInt();
    const QPoint pos = Canvas::Map(this, event->position());
    const int card = CardAt(pos);
    const int a = card >= 0 ? -1 : ActionAt(pos);
    if (card != hover_card || a != hover_action) {
        if (card >= 0 || a >= 0) {
            Sounds::Hover();
        }
        hover_card = card;
        hover_action = a;
        update();
    }
    setCursor(card >= 0 || a >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void ControllersPage::mousePressEvent(QMouseEvent* event) {
    const QPoint pos = Canvas::Map(this, event->position());
    if (event->button() == Qt::RightButton) {
        StopFind();
        emit Closed();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (clock.elapsed() < quiet_until) {
        return;
    }
    focus_player = event->spontaneous() ? 0 : property("channelPointerPlayer").toInt();
    if (const int card = CardAt(pos); card >= 0) {
        // The first click selects a card; a click on the selected card picks it to swap, and
        // with one picked, a click on another swaps them.
        if (picked >= 0 || (card == selected && action < 0)) {
            selected = card;
            action = -1;
            Pick(card);
        } else {
            selected = card;
            action = -1;
            Sounds::Click();
            update();
        }
    } else if (const int a = ActionAt(pos); a >= 0) {
        action = a;
        RunAction(a);
        update();
    }
}

void ControllersPage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    Canvas::Begin(p, this);
    p.setRenderHint(QPainter::Antialiasing);
    Art::PaintBackdrop(p, Canvas::Rect(this));

    p.setPen(Theme::Ink());
    p.setFont(Spotlight::Font(28, 750));
    p.drawText(QRectF(0, 28, Canvas::Width(this), 40), Qt::AlignCenter, tr("Controllers"));
    p.setPen(Theme::InkSoft());
    p.setFont(Spotlight::Font(14, 550));
    const QString hint = !editable ? tr("Close the game to rearrange players.")
                         : picked >= 0
                             ? tr("Now pick the player to swap with Player %1.").arg(picked + 1)
                             : tr("Press a button on a controller to join. Click a player to "
                                  "select it, click it again to swap; Enter on a free player "
                                  "connects the keyboard.");
    p.drawText(QRectF(0, 68, Canvas::Width(this), 24), Qt::AlignCenter, hint);

    const auto& players = Settings::values.players.GetValue();
    const QColor focus_color =
        focus_player >= 0 ? Theme::PlayerColor(focus_player) : Theme::Focus();
    for (int i = 0; i < Players::MaxPlayers; ++i) {
        const auto& player = players[static_cast<std::size_t>(i)];
        const bool active = player.connected;
        const QColor color = Theme::PlayerColor(i);
        const bool focus = action < 0 && i == selected;
        const bool is_picked = i == picked;
        const bool hovered = !focus && i == hover_card;
        const bool searching = i == finding_player;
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
        } else if (hovered) {
            // Under the pointer: lit, but not selected until clicked.
            edge = focus_color;
            edge.setAlpha(140);
        }
        Theme::PaintGlass(p, r, 20, fill, edge,
                          focus || is_picked ? 4.0 : hovered ? 2.5 : active ? 2.5 : 1.2);
        if (searching) {
            // The controller being searched for: a pulsing ring while it rumbles.
            const qreal pulse = 0.5 + 0.5 * std::sin(clock.elapsed() / 160.0);
            QColor ring = color;
            ring.setAlpha(static_cast<int>(90 + 140 * pulse));
            p.save();
            p.setPen(QPen(ring, 3));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(-8, -8, 8, 8), 26, 26);
            p.restore();
            update();
        }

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
        const bool hovered = !focus && i == hover_action;
        const bool can_find = !finding.empty() ||
                              (selected_player.connected && !DeviceOf(selected).empty());
        const bool enabled = (editable || static_cast<Action>(i) != Action::Connection) &&
                             (static_cast<Action>(i) != Action::Find || can_find);
        QColor edge = focus ? focus_color : Theme::GlassEdge();
        if (hovered) {
            edge = focus_color;
            edge.setAlpha(140);
        }
        Theme::PaintGlass(p, r, r.height() / 2, Theme::Glass(), edge,
                          focus ? 4.0 : hovered ? 2.5 : 1.5);
        QString label;
        switch (static_cast<Action>(i)) {
        case Action::Connection:
            label = selected_player.connected ? tr("Disconnect P%1").arg(selected + 1)
                                              : tr("Connect P%1").arg(selected + 1);
            break;
        case Action::Settings:
            label = tr("Button mapping");
            break;
        case Action::Find:
            label = finding.empty() ? tr("Find") : tr("Stop searching");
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
