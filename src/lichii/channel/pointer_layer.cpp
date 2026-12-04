// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRadialGradient>

#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "lichii/channel/channel_theme.h"
#include "lichii/channel/pointer_layer.h"

namespace Channel {

namespace {

constexpr int PollMs = 8;
constexpr qint64 HideAfterMs = 8000;
constexpr qint64 RecentreHoldMs = 500;
constexpr std::size_t TrailLength = 10;
constexpr std::size_t HandheldIndex = 8;

// Bits of Core::HID::NpadButton.
constexpr u64 ButtonA = 1ULL << 0;
constexpr u64 ButtonB = 1ULL << 1;
constexpr u64 StickL = 1ULL << 4;
constexpr u64 ButtonL = 1ULL << 6;
constexpr u64 ButtonR = 1ULL << 7;
constexpr u64 ButtonZL = 1ULL << 8;
constexpr u64 ButtonZR = 1ULL << 9;

constexpr float StickMax = 32767.0f;
// Motion reports rotation in turns per second.
constexpr float TurnsToRadians = 6.2831853f;

} // namespace

PointerLayer::PointerLayer(Core::HID::HIDCore& hid_core_, QWidget* parent)
    : QWidget(parent), hid_core(hid_core_) {
    setObjectName(QStringLiteral("channelPointerLayer"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    poll_timer.setInterval(PollMs);
    poll_timer.setTimerType(Qt::PreciseTimer);
    connect(&poll_timer, &QTimer::timeout, this, &PointerLayer::Poll);
    clock.start();
    if (parent) {
        parent->installEventFilter(this);
        setGeometry(parent->rect());
    }
    qApp->installEventFilter(this);
    hide();
    SetActive(true);
}

PointerLayer::~PointerLayer() {
    qApp->removeEventFilter(this);
}

void PointerLayer::SetEnabledFor(std::function<bool()> enabled) {
    enabled_for = std::move(enabled);
}

void PointerLayer::SetEmulationState(Pointer::EmulationState new_state) {
    state = new_state;
    SetActive(Pointer::PointersActive(state));
}

void PointerLayer::SetActive(bool new_active) {
    if (active == new_active) {
        return;
    }
    active = new_active;
    if (active) {
        // Buttons still held from the game count as held, not as new presses here.
        prime = true;
        last_poll = clock.elapsed();
        poll_timer.start();
    } else {
        poll_timer.stop();
        for (auto& player : players) {
            player.visible = false;
            player.trail.clear();
            player.velocity = {};
        }
        hide();
    }
    emit ActiveChanged(active);
}

QWidget* PointerLayer::TargetAt(QPointF position) const {
    QWidget* host = parentWidget();
    if (!host) {
        return nullptr;
    }
    QWidget* target = host->childAt(position.toPoint());
    return target ? target : host;
}

void PointerLayer::Hover(int index) {
    const auto& player = players[static_cast<std::size_t>(index)];
    const QPointF pos(player.position.x, player.position.y);
    QWidget* target = TargetAt(pos);
    if (!target) {
        return;
    }
    target->setProperty("channelPointerPlayer", index);
    const QPointF local = target->mapFrom(parentWidget(), pos);
    QMouseEvent move(QEvent::MouseMove, local, mapToGlobal(pos), Qt::NoButton, Qt::NoButton,
                     Qt::NoModifier);
    sending = true;
    QCoreApplication::sendEvent(target, &move);
    sending = false;
}

void PointerLayer::Click(int index) {
    const auto& player = players[static_cast<std::size_t>(index)];
    const QPointF pos(player.position.x, player.position.y);
    QWidget* target = TargetAt(pos);
    if (!target) {
        return;
    }
    target->setProperty("channelPointerPlayer", index);
    const QPointF local = target->mapFrom(parentWidget(), pos);
    QMouseEvent press(QEvent::MouseButtonPress, local, mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, local, mapToGlobal(pos), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    sending = true;
    QPointer<QWidget> guard(target);
    QCoreApplication::sendEvent(target, &press);
    if (guard) {
        QCoreApplication::sendEvent(target, &release);
    }
    sending = false;
}

void PointerLayer::SendKey(int index, int key) {
    QWidget* target = QApplication::focusWidget();
    if (!target || target->window() != window()) {
        target = TargetAt(QPointF(players[static_cast<std::size_t>(index)].position.x,
                                  players[static_cast<std::size_t>(index)].position.y));
    }
    if (target) {
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &press);
    }
}

void PointerLayer::Poll() {
    if (!active) {
        return;
    }
    const qint64 now = clock.elapsed();
    const float dt = std::clamp(static_cast<float>(now - last_poll) / 1000.0f, 0.001f, 0.05f);
    last_poll = now;
    const bool shown = enabled_for && enabled_for() && window()->isActiveWindow();
    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    bool any_visible = false;
    bool repaint = false;

    for (int i = 0; i < MaxPlayers; ++i) {
        auto& player = players[static_cast<std::size_t>(i)];
        auto* controller = hid_core.GetEmulatedControllerByIndex(static_cast<std::size_t>(i));
        if (i == 0 && (!controller || !controller->IsConnected())) {
            controller = hid_core.GetEmulatedControllerByIndex(HandheldIndex);
        }
        const bool connected = controller && controller->IsConnected();
        if (!connected) {
            if (player.connected || player.visible) {
                player = Player{};
                repaint = true;
            }
            continue;
        }
        if (!player.connected) {
            player.connected = true;
            player.position = Pointer::StartPosition(i, w, h);
        }

        const u64 buttons = static_cast<u64>(controller->GetNpadButtons().raw);
        const u64 pressed = prime ? 0 : (buttons & ~player.buttons);
        player.buttons = buttons;
        if (!shown) {
            continue;
        }

        // Gyro: yaw turns the pointer left and right, pitch moves it up and down.
        const auto motions = controller->GetMotions();
        auto gyro = motions[0].gyro;
        if (gyro.Length() == 0.0f) {
            gyro = motions[1].gyro;
        }
        if (gyro.Length() > 1e-5f) {
            player.seen_gyro = true;
        }
        const auto sticks = controller->GetSticks();
        float stick_x = static_cast<float>(sticks.right.x) / StickMax;
        float stick_y = static_cast<float>(sticks.right.y) / StickMax;
        if (i != 0 && std::abs(stick_x) + std::abs(stick_y) < 0.2f) {
            // Other players may point with the left stick too; player 1's moves the d-pad focus.
            stick_x = static_cast<float>(sticks.left.x) / StickMax;
            stick_y = static_cast<float>(sticks.left.y) / StickMax;
        }
        const auto step = Pointer::Advance(player.position, player.velocity, player.seen_gyro,
                                           gyro.elems[2] * TurnsToRadians, gyro.elems[0] * TurnsToRadians,
                                           stick_x, stick_y, dt, w, h);
        const float moved = std::abs(step.position.x - player.position.x) +
                            std::abs(step.position.y - player.position.y);
        player.position = step.position;
        player.velocity = step.velocity;

        // Hold the left stick in to bring the pointer back to the middle.
        if (buttons & StickL) {
            if (player.recentre_since < 0) {
                player.recentre_since = now;
            } else if (now - player.recentre_since >= RecentreHoldMs) {
                player.position = Pointer::Centre(w, h);
                player.velocity = {};
                player.recentre_since = now + 1000000; // Once per hold.
                player.last_motion = now;
                player.visible = true;
                Hover(i);
            }
        } else {
            player.recentre_since = -1;
        }

        if (moved > 0.4f) {
            player.visible = true;
            player.last_motion = now;
            Hover(i);
        }
        if (player.visible && now - player.last_motion > HideAfterMs) {
            player.visible = false;
            player.trail.clear();
            repaint = true;
        }
        if (player.visible) {
            player.trail.push_front(QPointF(player.position.x, player.position.y));
            while (player.trail.size() > TrailLength) {
                player.trail.pop_back();
            }
            repaint = true;
            any_visible = true;
        }

        if (pressed != 0) {
            player.visible = true;
            player.last_motion = now;
            // Player 1's A and B already reach the page as Enter and Escape through the
            // controller navigation, which acts on what the pointer hovers.
            if ((pressed & ButtonA) && i != 0) {
                Click(i);
            }
            if ((pressed & ButtonB) && i != 0) {
                SendKey(i, Qt::Key_Escape);
            }
            if (pressed & (ButtonL | ButtonZL)) {
                SendKey(i, Qt::Key_PageUp);
            }
            if (pressed & (ButtonR | ButtonZR)) {
                SendKey(i, Qt::Key_PageDown);
            }
        }
    }
    prime = false;

    const bool want_visible = shown && any_visible;
    if (want_visible != isVisible()) {
        setVisible(want_visible);
    }
    if (want_visible) {
        raise();
    }
    if (repaint && isVisible()) {
        update();
    }
}

bool PointerLayer::eventFilter(QObject* watched, QEvent* event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize) {
        setGeometry(parentWidget()->rect());
        for (auto& player : players) {
            player.position =
                Pointer::Clamp(player.position, static_cast<float>(width()),
                               static_cast<float>(height()));
        }
    } else if (active && !sending && event->type() == QEvent::MouseMove) {
        // The mouse moves player 1's pointer while it is over the window.
        auto* widget = qobject_cast<QWidget*>(watched);
        if (widget && widget->window() == window() && parentWidget() &&
            parentWidget()->isAncestorOf(widget)) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const QPointF pos = parentWidget()->mapFromGlobal(mouse->globalPosition());
            auto& player = players[0];
            player.position = Pointer::Clamp({static_cast<float>(pos.x()),
                                              static_cast<float>(pos.y())},
                                             static_cast<float>(width()),
                                             static_cast<float>(height()));
            player.velocity = {};
            player.trail.clear();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PointerLayer::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const qreal unit = std::max(8.0, std::min(width(), height()) / 90.0);
    // Draw player 1 last so it sits on top.
    for (int i = MaxPlayers - 1; i >= 0; --i) {
        const auto& player = players[static_cast<std::size_t>(i)];
        if (!player.visible || player.trail.empty()) {
            continue;
        }
        const QColor color = Theme::PlayerColor(i);
        // Fading trail.
        for (std::size_t t = player.trail.size(); t-- > 1;) {
            QColor c = color;
            c.setAlphaF(0.35 * (1.0 - static_cast<double>(t) / TrailLength));
            p.setBrush(c);
            const qreal r = unit * 0.55 * (1.0 - static_cast<double>(t) / (TrailLength + 2));
            p.drawEllipse(player.trail[t], r, r);
        }
        const QPointF c = player.trail.front();
        // Glow.
        QRadialGradient glow(c, unit * 2.4);
        QColor inner = color;
        inner.setAlpha(150);
        QColor outer = color;
        outer.setAlpha(0);
        glow.setColorAt(0.0, inner);
        glow.setColorAt(1.0, outer);
        p.setBrush(glow);
        p.drawEllipse(c, unit * 2.4, unit * 2.4);
        // Bright core with a white centre, like a laser dot.
        p.setBrush(color);
        p.drawEllipse(c, unit * 0.75, unit * 0.75);
        p.setBrush(QColor(255, 255, 255, 230));
        p.drawEllipse(c, unit * 0.32, unit * 0.32);
        // Player number beside the dot.
        p.setFont(Spotlight::Font(static_cast<int>(unit * 1.1), 800));
        p.setPen(color);
        p.drawText(QRectF(c.x() + unit * 1.2, c.y() - unit * 2.6, unit * 4, unit * 1.6),
                   Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("P%1").arg(i + 1));
        p.setPen(Qt::NoPen);
    }
}

} // namespace Channel
