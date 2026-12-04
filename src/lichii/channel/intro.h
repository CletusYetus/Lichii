// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QPixmap>
#include <QRectF>
#include <QVariantAnimation>
#include <QWidget>

namespace Channel {

// The startup animation over the Channel home: the Lichii logo pops in, shakes, then flies to
// its place in the header as the home shows through. A key, a click or a button skips it.
class Intro final : public QWidget {
    Q_OBJECT

public:
    // `target` is where the header logo sits, in canvas units.
    Intro(const QRectF& target, QWidget* parent);

    void Skip();

signals:
    void Finished();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    QRectF target;
    QPixmap logo;
    QVariantAnimation clock;
    bool done = false;
};

} // namespace Channel
