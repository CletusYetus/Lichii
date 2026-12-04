// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>

#include <QImage>
#include <QList>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

#include "common/common_types.h"
#include "lichii/channel/grid_math.h"

class ControllerNavigation;
class GameList;

namespace Core::HID {
class HIDCore;
}
namespace PlayTime {
class PlayTimeManager;
}

namespace Channel {

class Banner;
class ControllersPage;

// One game as the Channel home shows it, copied from the game list model.
struct Tile {
    QString path;
    u64 program_id = 0;
    QString title;
    QPixmap icon;
};

// The Channel home screen: a paged grid of game tiles with a bar of options below.
class Home final : public QWidget {
    Q_OBJECT

public:
    Home(GameList* games, const PlayTime::PlayTimeManager& playtime, Core::HID::HIDCore& hid_core,
         QWidget* parent);
    ~Home() override;

    // Controller buttons drive the page only while this returns true (no game in front).
    void SetInputAllowed(std::function<bool()> allowed);

    // The suspended game, shown with a badge and its paused frame; empty path for none.
    void SetSuspended(const QString& path, const QImage& frame);
    const QString& SuspendedPath() const {
        return suspended_path;
    }

    // Opens the banner of the game at path, for example after the Home menu.
    void ShowBanner(const QString& path);
    void CloseBanner();
    void ShowControllers();
    // Whether players may be rearranged now (no game running or suspended).
    void SetControllersEditable(bool editable);

    // Where each pointer may land, in this widget's coordinates; used by the pointer layer.
    int TileAt(QPoint position) const;
    int BarButtonAt(QPoint position) const;
    // Hover from a pointer, and a press of A on what it hovers.
    void PointerHover(int player, QPoint position);
    void PointerPress(int player, QPoint position);
    void PageBy(int delta);

    enum class BarButton { Settings, Controllers, AddFolder, Interface, Count };

signals:
    void LaunchRequested(const QString& path, u64 program_id);
    void ResumeRequested();
    void CloseSuspendedRequested();
    void PerGameSettingsRequested(u64 program_id, const std::string& path);
    void SettingsRequested();
    void ControllersChanged();
    void AddFolderRequested();
    void InterfaceRequested();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void Rebuild();
    void ScheduleRebuild();
    Grid::Shape Shape() const;
    QRectF GridArea() const;
    QRectF BarArea() const;
    QRectF TileRect(int slot) const;
    QRectF BarButtonRect(int button) const;
    int Page() const;
    void Select(int index);
    void Activate();
    void ActivateBar(int button);
    void OpenBanner(int index);
    QString BarLabel(int button) const;

    GameList* games;
    const PlayTime::PlayTimeManager& playtime;
    ControllerNavigation* navigation;
    std::function<bool()> input_allowed;
    QList<Tile> tiles;
    QTimer rebuild_timer;
    QTimer clock_timer;
    int selected = 0;
    int page = 0;
    int bar_selected = -1;   // >= 0 while focus is on the bottom bar.
    int hovered = -1;
    int bar_hovered = -1;
    int focus_player = -1;   // Player whose pointer moved the focus last; -1 for keys.
    QVariantAnimation grow;  // Scale of the hovered tile.
    QVariantAnimation slide; // Page change offset.
    int slide_from = 0;
    QString suspended_path;
    QImage suspended_frame;
    QPointer<Banner> banner;
    QPointer<ControllersPage> controllers;
    Core::HID::HIDCore& hid_core;
    bool controllers_editable = true;
};

// The full-page preview of one game: art, title, playtime and Play / Settings / Back.
class Banner final : public QWidget {
    Q_OBJECT

public:
    Banner(const Tile& tile, bool suspended, const QImage& frame, const QString& playtime,
           QWidget* parent);

    int ButtonAt(QPoint position) const;
    void PointerHover(QPoint position);
    void PointerPress(QPoint position);

signals:
    void PlayRequested();
    void ResumeRequested();
    void CloseGameRequested();
    void SettingsRequested();
    void BackRequested();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    enum class Button { Play, Close, Settings, Back };
    QList<Button> Buttons() const;
    QRectF ButtonRect(int index) const;
    void Press(int index);

    Tile tile;
    bool suspended;
    QImage frame;
    QString playtime_text;
    int selected = 0;
    QVariantAnimation intro;
    QVariantAnimation drift;
};

} // namespace Channel
