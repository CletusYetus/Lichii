// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <numbers>

#include <QEasingCurve>
#include <QIcon>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "lichii/channel/canvas.h"
#include "lichii/channel/channel_art.h"
#include "lichii/channel/channel_theme.h"
#include "lichii/channel/intro.h"
#include "lichii/spotlight/theme.h"

namespace Channel {

namespace {

// The phases, in milliseconds: pop in, shake, fly to the header.
constexpr qreal PopMs = 520;
constexpr qreal ShakeMs = 640;
constexpr qreal FlyMs = 760;
constexpr qreal TotalMs = PopMs + ShakeMs + FlyMs;
constexpr qreal BigLogo = 300; // Canvas units.

qreal Phase(qreal ms, qreal start, qreal length) {
    return std::clamp((ms - start) / length, 0.0, 1.0);
}

} // namespace

Intro::Intro(const QRectF& target_, QWidget* parent) : QWidget(parent), target(target_) {
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::StrongFocus);
    logo = QIcon(QStringLiteral(":/img/lichii.ico")).pixmap(QSize(256, 256));
    clock.setStartValue(0.0);
    clock.setEndValue(TotalMs);
    clock.setDuration(static_cast<int>(TotalMs));
    connect(&clock, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(&clock, &QVariantAnimation::finished, this, [this] {
        if (!done) {
            done = true;
            emit Finished();
        }
    });
    clock.start();
}

void Intro::Skip() {
    if (done) {
        return;
    }
    done = true;
    clock.stop();
    emit Finished();
}

void Intro::keyPressEvent(QKeyEvent* event) {
    Skip();
    event->accept();
}

void Intro::mousePressEvent(QMouseEvent* event) {
    Skip();
    event->accept();
}

void Intro::paintEvent(QPaintEvent*) {
    QPainter p(this);
    Canvas::Begin(p, this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF area = Canvas::Rect(this);
    const qreal ms = clock.currentValue().toReal();

    const qreal pop = QEasingCurve(QEasingCurve::OutBack).valueForProgress(Phase(ms, 0, PopMs));
    const qreal shake = Phase(ms, PopMs, ShakeMs);
    const qreal fly =
        QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(Phase(ms, PopMs + ShakeMs, FlyMs));

    // The backdrop covers the home, then fades as the logo flies off.
    p.setOpacity(1.0 - fly);
    Art::PaintBackdrop(p, area);
    p.setOpacity(1.0);

    // Big and centred, then shrinking into the header logo's place.
    const qreal big = BigLogo * (0.45 + 0.55 * pop);
    const QRectF start(area.center().x() - big / 2, area.center().y() - big / 2 - 30, big, big);
    const QRectF rect(start.left() + (target.left() - start.left()) * fly,
                      start.top() + (target.top() - start.top()) * fly,
                      start.width() + (target.width() - start.width()) * fly,
                      start.height() + (target.height() - start.height()) * fly);

    // A shake that dies away: a wobble around the middle and a little sideways jolt.
    const qreal fade_out = 1.0 - shake;
    const qreal angle = shake > 0 && shake < 1
                            ? 11.0 * std::sin(shake * 7 * std::numbers::pi) * fade_out
                            : 0.0;
    const qreal jolt = shake > 0 && shake < 1
                           ? 16.0 * std::sin(shake * 9 * std::numbers::pi) * fade_out
                           : 0.0;

    p.save();
    p.setOpacity(std::clamp(Phase(ms, 0, PopMs * 0.5), 0.0, 1.0));
    p.translate(rect.center() + QPointF(jolt, 0));
    p.rotate(angle);
    p.drawPixmap(QRectF(-rect.width() / 2, -rect.height() / 2, rect.width(), rect.height()),
                 logo, logo.rect());
    p.restore();

    // The name under the big logo, gone by the time it flies.
    const qreal name_opacity = std::clamp(Phase(ms, PopMs * 0.6, PopMs * 0.5), 0.0, 1.0) *
                               (1.0 - std::clamp(fly * 2.5, 0.0, 1.0));
    if (name_opacity > 0) {
        p.setOpacity(name_opacity);
        p.setPen(Theme::Ink());
        p.setFont(Spotlight::DisplayFont(56));
        p.drawText(QRectF(0, start.bottom() + 24, area.width(), 80), Qt::AlignCenter,
                   tr("Lichii"));
    }
}

} // namespace Channel
