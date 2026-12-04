// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <QElapsedTimer>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QWidget>

namespace Channel {

// Full-page on-screen keyboard, so a name can be typed with a controller. A physical keyboard
// types into it too. B (Escape) cancels.
class TextEntry final : public QWidget {
    Q_OBJECT

public:
    TextEntry(const QString& title, const QString& text, int max_bytes, QWidget* parent);

signals:
    void Accepted(const QString& text);
    void Cancelled();

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    enum Special { Shift = -1, Space = -2, Back = -3, Done = -4 };

    int RowCount() const;
    int ColumnCount(int row) const;
    QRectF KeyRect(int row, int column) const;
    // A letter key's character, or a Special for the bottom row.
    int KeyAt(int row, int column) const;
    bool Hit(QPoint position, int& row, int& column) const;
    void Press(int row, int column);
    void Insert(const QString& characters);

    QString title;
    QString text;
    int max_bytes;
    bool shift = false;
    int row = 1;
    int column = 0;
    int hover_row = -1;
    int hover_column = -1;
    QElapsedTimer age;
};

// Full-page grid of the pictures in the user's Pictures, Desktop and Downloads folders, so a
// picture can be chosen with a controller. Its first card opens the file browser.
class PicturePicker final : public QWidget {
    Q_OBJECT

public:
    explicit PicturePicker(QWidget* parent);

signals:
    void Chosen(const QString& path);
    void Cancelled();

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    struct Thumb {
        QString path;
        QImage image;
    };

    int Columns() const;
    int CardCount() const;
    QRectF CardRect(int card) const;
    QRectF ViewArea() const;
    int CardAt(QPoint position) const;
    void Press(int card);
    void KeepVisible();

    std::vector<Thumb> thumbs;
    bool loading = true;
    int selected = 0;
    int hover = -1;
    qreal scroll = 0;
    QElapsedTimer age;
};

} // namespace Channel
