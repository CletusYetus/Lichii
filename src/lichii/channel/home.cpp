// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <numbers>

#include <QDateTime>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSet>
#include <QStandardItemModel>
#include <QWheelEvent>

#include "frontend_common/play_time_manager.h"
#include "lichii/channel/channel_theme.h"
#include "lichii/channel/controllers_page.h"
#include "lichii/channel/home.h"
#include "lichii/game/game_list.h"
#include "lichii/spotlight/hero_art.h"
#include "lichii/spotlight/theme.h"
#include "lichii/util/controller_navigation.h"
#include "qt_common/game_list/game_list_p.h"

namespace Channel {

namespace {

constexpr int BarHeight = 112;
constexpr int Gap = 24;

QPixmap DecorationOf(const QStandardItem* item) {
    const QVariant data = item->data(Qt::DecorationRole);
    if (data.canConvert<QPixmap>()) {
        return data.value<QPixmap>();
    }
    if (data.canConvert<QIcon>()) {
        return data.value<QIcon>().pixmap(256, 256);
    }
    return {};
}

void CollectGames(const QStandardItem* parent, QList<Tile>& out, QSet<QString>& seen) {
    for (int row = 0; row < parent->rowCount(); ++row) {
        const QStandardItem* item = parent->child(row);
        if (item == nullptr) {
            continue;
        }
        const auto type = item->data(GameListItem::TypeRole).value<GameListItemType>();
        if (type == GameListItemType::Game) {
            const QString path = item->data(GameListItemPath::FullPathRole).toString();
            if (path.isEmpty() || seen.contains(path)) {
                continue;
            }
            seen.insert(path);
            out.append({path, item->data(GameListItemPath::ProgramIdRole).toULongLong(),
                        item->data(GameListItemPath::TitleRole).toString(), DecorationOf(item)});
        } else if (item->hasChildren()) {
            CollectGames(item, out, seen);
        }
    }
}

// Draws a game's picture into rect: its wide art when known, else its icon on a tinted panel.
void PaintTileArt(QPainter& p, const QRectF& rect, const Tile& tile, qreal radius,
                  const QImage& override_frame = {}) {
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);
    p.setClipPath(clip);
    const QImage art = override_frame.isNull() ? Spotlight::HeroArt::Instance().Image(tile.program_id)
                                               : override_frame;
    if (!art.isNull()) {
        const QSizeF scaled = QSizeF(art.size()).scaled(rect.size(), Qt::KeepAspectRatioByExpanding);
        const QRectF target(rect.center().x() - scaled.width() / 2,
                            rect.center().y() - scaled.height() / 2, scaled.width(),
                            scaled.height());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target, art);
    } else {
        QColor tint = Spotlight::HeroArt::Tint(tile.icon);
        tint.setAlpha(255);
        QLinearGradient wash(rect.topLeft(), rect.bottomRight());
        wash.setColorAt(0.0, tint.lighter(150));
        wash.setColorAt(1.0, tint.darker(160));
        p.fillRect(rect, wash);
        if (!tile.icon.isNull()) {
            const qreal side = std::min(rect.height() * 0.72, rect.width() * 0.5);
            const QRectF icon(rect.center().x() - side / 2, rect.center().y() - side / 2, side, side);
            QPainterPath round;
            round.addRoundedRect(icon, side * 0.12, side * 0.12);
            p.setClipPath(round, Qt::IntersectClip);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawPixmap(icon, tile.icon, QRectF(tile.icon.rect()));
        }
    }
    p.restore();
}

} // namespace

Home::Home(GameList* games_, const PlayTime::PlayTimeManager& playtime_,
           Core::HID::HIDCore& hid_core_, QWidget* parent)
    : QWidget(parent), games(games_), playtime(playtime_),
      navigation(new ControllerNavigation(hid_core_, this)), hid_core(hid_core_) {
    setObjectName(QStringLiteral("channelHome"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    rebuild_timer.setSingleShot(true);
    rebuild_timer.setInterval(120);
    connect(&rebuild_timer, &QTimer::timeout, this, &Home::Rebuild);
    auto* model = games->GetModel();
    connect(model, &QAbstractItemModel::rowsInserted, this, &Home::ScheduleRebuild);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &Home::ScheduleRebuild);
    connect(model, &QAbstractItemModel::modelReset, this, &Home::ScheduleRebuild);
    connect(model, &QAbstractItemModel::dataChanged, this, &Home::ScheduleRebuild);
    connect(&Spotlight::HeroArt::Instance(), &Spotlight::HeroArt::Ready, this,
            qOverload<>(&QWidget::update));

    clock_timer.setInterval(15000);
    connect(&clock_timer, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    clock_timer.start();

    grow.setStartValue(0.0);
    grow.setEndValue(1.0);
    grow.setDuration(140);
    grow.setEasingCurve(QEasingCurve::OutCubic);
    connect(&grow, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    slide.setStartValue(1.0);
    slide.setEndValue(0.0);
    slide.setDuration(220);
    slide.setEasingCurve(QEasingCurve::OutCubic);
    connect(&slide, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));

    connect(navigation, &ControllerNavigation::TriggerKeyboardEvent, this, [this](Qt::Key key) {
        if (!isVisible() || !isActiveWindow() || (input_allowed && !input_allowed())) {
            return;
        }
        QWidget* target = controllers ? static_cast<QWidget*>(controllers.data())
                          : banner    ? static_cast<QWidget*>(banner.data())
                                      : this;
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &press);
    });
    Rebuild();
}

Home::~Home() {
    navigation->UnloadController();
}

void Home::SetInputAllowed(std::function<bool()> allowed) {
    input_allowed = std::move(allowed);
}

void Home::ScheduleRebuild() {
    rebuild_timer.start();
}

void Home::Rebuild() {
    QList<Tile> next;
    QSet<QString> seen;
    CollectGames(games->GetModel()->invisibleRootItem(), next, seen);
    std::stable_sort(next.begin(), next.end(), [](const Tile& a, const Tile& b) {
        return QString::localeAwareCompare(a.title, b.title) < 0;
    });
    const QString keep = selected >= 0 && selected < tiles.size() ? tiles[selected].path : QString{};
    tiles = std::move(next);
    selected = 0;
    for (int i = 0; i < tiles.size(); ++i) {
        if (tiles[i].path == keep) {
            selected = i;
            break;
        }
    }
    page = std::clamp(page, 0, Grid::PageCount(static_cast<int>(tiles.size()), Shape()) - 1);
    for (const auto& tile : tiles) {
        if (tile.program_id != 0) {
            Spotlight::HeroArt::Instance().Request(tile.program_id, tile.title);
        }
    }
    update();
}

void Home::SetSuspended(const QString& path, const QImage& frame) {
    suspended_path = path;
    suspended_frame = frame;
    update();
}

Grid::Shape Home::Shape() const {
    const QRectF area = GridArea();
    return Grid::ShapeFor(static_cast<int>(area.width()), static_cast<int>(area.height()), 220,
                          Gap);
}

QRectF Home::GridArea() const {
    const qreal margin_x = std::max(40.0, width() * 0.06);
    return QRectF(margin_x, 64, width() - 2 * margin_x, height() - BarHeight - 64 - 40);
}

QRectF Home::BarArea() const {
    return QRectF(0, height() - BarHeight, width(), BarHeight);
}

QRectF Home::TileRect(int slot) const {
    const auto shape = Shape();
    const QRectF area = GridArea();
    const qreal tile_w = (area.width() - Gap * (shape.columns - 1)) / shape.columns;
    const qreal tile_h = std::min(tile_w * 9 / 16,
                                  (area.height() - Gap * (shape.rows - 1)) / shape.rows);
    const qreal used_h = tile_h * shape.rows + Gap * (shape.rows - 1);
    const qreal top = area.top() + (area.height() - used_h) / 2;
    const int col = slot % shape.columns;
    const int row = slot / shape.columns;
    return QRectF(area.left() + col * (tile_w + Gap), top + row * (tile_h + Gap), tile_w, tile_h);
}

QRectF Home::BarButtonRect(int button) const {
    const QRectF bar = BarArea();
    const qreal h = 64;
    const qreal w = std::clamp(width() * 0.12, 120.0, 220.0);
    const qreal y = bar.center().y() - h / 2 + 6;
    const qreal margin = std::max(32.0, width() * 0.04);
    // Two buttons on each side of the clock.
    switch (static_cast<BarButton>(button)) {
    case BarButton::Settings:
        return QRectF(margin, y, w, h);
    case BarButton::Controllers:
        return QRectF(margin + w + 16, y, w, h);
    case BarButton::AddFolder:
        return QRectF(width() - margin - 2 * w - 16, y, w, h);
    case BarButton::Interface:
        return QRectF(width() - margin - w, y, w, h);
    case BarButton::Count:
        break;
    }
    return {};
}

QString Home::BarLabel(int button) const {
    switch (static_cast<BarButton>(button)) {
    case BarButton::Settings:
        return tr("Settings");
    case BarButton::Controllers:
        return tr("Controllers");
    case BarButton::AddFolder:
        return tr("Add games");
    case BarButton::Interface:
        return tr("Interface");
    case BarButton::Count:
        break;
    }
    return {};
}

int Home::Page() const {
    return page;
}

int Home::TileAt(QPoint position) const {
    const auto shape = Shape();
    const int first = page * Grid::PageSize(shape);
    for (int slot = 0; slot < Grid::PageSize(shape); ++slot) {
        if (first + slot < tiles.size() && TileRect(slot).contains(position)) {
            return first + slot;
        }
    }
    return -1;
}

int Home::BarButtonAt(QPoint position) const {
    for (int i = 0; i < static_cast<int>(BarButton::Count); ++i) {
        if (BarButtonRect(i).contains(position)) {
            return i;
        }
    }
    return -1;
}

void Home::Select(int index) {
    if (tiles.isEmpty()) {
        return;
    }
    index = std::clamp(index, 0, static_cast<int>(tiles.size()) - 1);
    const int new_page = index / Grid::PageSize(Shape());
    if (new_page != page) {
        slide_from = new_page > page ? 1 : -1;
        page = new_page;
        slide.start();
    }
    if (index != selected) {
        selected = index;
        grow.stop();
        grow.start();
    }
    update();
}

void Home::PageBy(int delta) {
    const auto shape = Shape();
    const int pages = Grid::PageCount(static_cast<int>(tiles.size()), shape);
    const int next = std::clamp(page + delta, 0, pages - 1);
    if (next == page) {
        return;
    }
    const int slot = selected % Grid::PageSize(shape);
    Select(std::min(next * Grid::PageSize(shape) + slot, static_cast<int>(tiles.size()) - 1));
}

void Home::Activate() {
    if (bar_selected >= 0) {
        ActivateBar(bar_selected);
    } else if (selected >= 0 && selected < tiles.size()) {
        OpenBanner(selected);
    }
}

void Home::ActivateBar(int button) {
    switch (static_cast<BarButton>(button)) {
    case BarButton::Settings:
        emit SettingsRequested();
        break;
    case BarButton::Controllers:
        ShowControllers();
        break;
    case BarButton::AddFolder:
        emit AddFolderRequested();
        break;
    case BarButton::Interface:
        emit InterfaceRequested();
        break;
    case BarButton::Count:
        break;
    }
}

void Home::ShowBanner(const QString& path) {
    for (int i = 0; i < tiles.size(); ++i) {
        if (tiles[i].path == path) {
            Select(i);
            OpenBanner(i);
            return;
        }
    }
}

void Home::CloseBanner() {
    if (banner) {
        banner->deleteLater();
        banner = nullptr;
    }
    setFocus(Qt::OtherFocusReason);
    update();
}

void Home::ShowControllers() {
    if (controllers) {
        return;
    }
    controllers = new ControllersPage(hid_core, this);
    controllers->SetEditable(controllers_editable);
    controllers->setGeometry(rect());
    connect(controllers, &ControllersPage::Changed, this, &Home::ControllersChanged);
    connect(controllers, &ControllersPage::InputSettingsRequested, this, &Home::SettingsRequested);
    connect(controllers, &ControllersPage::Closed, this, [this] {
        controllers->deleteLater();
        controllers = nullptr;
        if (banner) {
            banner->setFocus(Qt::OtherFocusReason);
        } else {
            setFocus(Qt::OtherFocusReason);
        }
    });
    controllers->show();
    controllers->raise();
    controllers->setFocus(Qt::OtherFocusReason);
}

void Home::SetControllersEditable(bool editable) {
    controllers_editable = editable;
    if (controllers) {
        controllers->SetEditable(editable);
    }
}

void Home::OpenBanner(int index) {
    CloseBanner();
    const Tile& tile = tiles[index];
    const bool suspended = !suspended_path.isEmpty() && tile.path == suspended_path;
    const u64 seconds = tile.program_id ? playtime.GetPlayTime(tile.program_id) : 0;
    const QString played =
        seconds ? tr("Played %1")
                      .arg(QString::fromStdString(
                          PlayTime::PlayTimeManager::GetReadablePlayTime(seconds)))
                : QString{};
    banner = new Banner(tile, suspended, suspended ? suspended_frame : QImage{}, played, this);
    banner->setGeometry(rect());
    const QString path = tile.path;
    const u64 id = tile.program_id;
    connect(banner, &Banner::PlayRequested, this, [this, path, id] {
        CloseBanner();
        emit LaunchRequested(path, id);
    });
    connect(banner, &Banner::ResumeRequested, this, [this] {
        CloseBanner();
        emit ResumeRequested();
    });
    connect(banner, &Banner::CloseGameRequested, this, [this] {
        CloseBanner();
        emit CloseSuspendedRequested();
    });
    connect(banner, &Banner::SettingsRequested, this,
            [this, path, id] { emit PerGameSettingsRequested(id, path.toStdString()); });
    connect(banner, &Banner::BackRequested, this, &Home::CloseBanner);
    banner->show();
    banner->setFocus(Qt::OtherFocusReason);
}

void Home::PointerHover(int, QPoint position) {
    if (banner) {
        banner->PointerHover(banner->mapFrom(this, position));
        return;
    }
    const int tile = TileAt(position);
    const int button = BarButtonAt(position);
    if (tile >= 0) {
        bar_selected = -1;
        Select(tile);
    } else if (button >= 0 && button != bar_selected) {
        bar_selected = button;
        update();
    }
}

void Home::PointerPress(int player, QPoint position) {
    if (banner) {
        banner->PointerPress(banner->mapFrom(this, position));
        return;
    }
    PointerHover(player, position);
    if (TileAt(position) >= 0 || BarButtonAt(position) >= 0) {
        Activate();
    }
}

void Home::keyPressEvent(QKeyEvent* event) {
    if (event->key() != Qt::Key_Return && event->key() != Qt::Key_Enter) {
        focus_player = -1;
    }
    const auto shape = Shape();
    const int count = static_cast<int>(tiles.size());
    const auto move = [&](Grid::Move m) {
        const auto cursor = Grid::Step(selected, count, shape, m);
        if (cursor.to_bar) {
            bar_selected = 0;
            update();
        } else if (cursor.index >= 0) {
            Select(cursor.index);
        }
    };
    switch (event->key()) {
    case Qt::Key_Left:
        if (bar_selected >= 0) {
            bar_selected = std::max(0, bar_selected - 1);
            update();
        } else {
            move(Grid::Move::Left);
        }
        break;
    case Qt::Key_Right:
        if (bar_selected >= 0) {
            bar_selected = std::min(static_cast<int>(BarButton::Count) - 1, bar_selected + 1);
            update();
        } else {
            move(Grid::Move::Right);
        }
        break;
    case Qt::Key_Up:
        if (bar_selected >= 0) {
            bar_selected = -1;
            update();
        } else {
            move(Grid::Move::Up);
        }
        break;
    case Qt::Key_Down:
        if (bar_selected < 0) {
            move(Grid::Move::Down);
        }
        break;
    case Qt::Key_PageUp:
        PageBy(-1);
        break;
    case Qt::Key_PageDown:
        PageBy(1);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        Activate();
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void Home::leaveEvent(QEvent*) {
    hovered = -1;
    bar_hovered = -1;
    update();
}

void Home::mouseMoveEvent(QMouseEvent* event) {
    // The real mouse is player 1; the pointer layer marks its own events with the player.
    focus_player = event->spontaneous() ? 0 : property("channelPointerPlayer").toInt();
    const QPoint pos = event->position().toPoint();
    const int tile = TileAt(pos);
    const int button = BarButtonAt(pos);
    if (tile != hovered || button != bar_hovered) {
        hovered = tile;
        bar_hovered = button;
        if (tile >= 0) {
            bar_selected = -1;
            Select(tile);
        } else if (button >= 0) {
            bar_selected = button;
        }
        setCursor(tile >= 0 || button >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
}

void Home::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPoint pos = event->position().toPoint();
    if (const int tile = TileAt(pos); tile >= 0) {
        bar_selected = -1;
        Select(tile);
        OpenBanner(tile);
    } else if (const int button = BarButtonAt(pos); button >= 0) {
        ActivateBar(button);
    } else if (pos.y() < BarArea().top()) {
        // Arrows at the sides of the grid.
        if (pos.x() < GridArea().left()) {
            PageBy(-1);
        } else if (pos.x() > GridArea().right()) {
            PageBy(1);
        }
    }
}

void Home::wheelEvent(QWheelEvent* event) {
    const int delta = event->angleDelta().y();
    if (std::abs(delta) >= 60) {
        PageBy(delta > 0 ? -1 : 1);
    }
    event->accept();
}

void Home::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (banner) {
        banner->setGeometry(rect());
    }
    if (controllers) {
        controllers->setGeometry(rect());
    }
    page = std::clamp(page, 0, Grid::PageCount(static_cast<int>(tiles.size()), Shape()) - 1);
}

void Home::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!banner && !controllers) {
        setFocus(Qt::OtherFocusReason);
    }
}

void Home::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    Theme::PaintBackdrop(p, rect());

    const auto shape = Shape();
    const int page_size = Grid::PageSize(shape);
    const int pages = Grid::PageCount(static_cast<int>(tiles.size()), shape);
    const qreal offset = slide.state() == QAbstractAnimation::Running
                             ? slide.currentValue().toReal() * slide_from * width() * 0.25
                             : 0.0;

    // Tiles of the current page; empty slots are faint placeholders.
    p.save();
    p.translate(offset, 0);
    const QFont name_font = Spotlight::Font(15, 650);
    QRectF selected_rect;
    for (int slot = 0; slot < page_size; ++slot) {
        const int index = page * page_size + slot;
        QRectF r = TileRect(slot);
        if (index >= tiles.size()) {
            Theme::PaintGlass(p, r, 18, Theme::Placeholder(), Theme::GlassEdge(), 1.2);
            continue;
        }
        const Tile& tile = tiles[index];
        const bool focus = bar_selected < 0 && index == selected;
        if (focus) {
            const qreal g = grow.state() == QAbstractAnimation::Running
                                ? grow.currentValue().toReal()
                                : 1.0;
            const qreal d = 0.05 * g;
            r = r.adjusted(-r.width() * d / 2, -r.height() * d / 2, r.width() * d / 2,
                           r.height() * d / 2);
            selected_rect = r;
        }
        const bool suspended = !suspended_path.isEmpty() && tile.path == suspended_path;
        const QColor focus_color =
            focus_player >= 0 ? Theme::PlayerColor(focus_player) : Theme::Highlight();
        const QColor edge = focus       ? focus_color
                            : suspended ? Theme::PlayerColor(0)
                                        : Theme::GlassEdge();
        Theme::PaintGlass(p, r, 18, Theme::Glass(), edge, focus || suspended ? 3.0 : 1.5);
        PaintTileArt(p, r.adjusted(7, 7, -7, -7), tile, 13,
                     suspended ? suspended_frame : QImage{});
        if (suspended) {
            const QString badge = tr("Suspended");
            p.setFont(Spotlight::Font(12, 700));
            const qreal bw = p.fontMetrics().horizontalAdvance(badge) + 20;
            const QRectF b(r.left() + 14, r.top() + 14, bw, 24);
            p.setPen(Qt::NoPen);
            p.setBrush(Theme::PlayerColor(0));
            p.drawRoundedRect(b, 12, 12);
            p.setPen(Qt::white);
            p.drawText(b, Qt::AlignCenter, badge);
        }
    }
    // The focused tile's name sits on a label below it.
    if (!selected_rect.isNull() && selected >= 0 && selected < tiles.size()) {
        p.setFont(name_font);
        const QString name = p.fontMetrics().elidedText(tiles[selected].title, Qt::ElideRight,
                                                        static_cast<int>(selected_rect.width() * 1.4));
        const qreal w = p.fontMetrics().horizontalAdvance(name) + 28;
        QRectF label(selected_rect.center().x() - w / 2, selected_rect.bottom() - 18, w, 34);
        label.moveLeft(std::clamp(label.left(), 8.0, width() - w - 8.0));
        Theme::PaintGlass(p, label, 17, Theme::Glass(),
                          focus_player >= 0 ? Theme::PlayerColor(focus_player)
                                            : Theme::Highlight(),
                          2);
        p.setPen(Theme::Ink());
        p.drawText(label, Qt::AlignCenter, name);
    }
    p.restore();

    if (tiles.isEmpty()) {
        p.setPen(Theme::InkSoft());
        p.setFont(Spotlight::Font(18, 600));
        p.drawText(GridArea(), Qt::AlignCenter,
                   games->IsPopulating() ? tr("Looking for games…")
                                         : tr("No games yet. Choose \"Add games\" below."));
    }

    // Page arrows and dots.
    if (pages > 1) {
        p.setPen(Qt::NoPen);
        const QRectF area = GridArea();
        for (int i = 0; i < pages; ++i) {
            const qreal x = width() / 2.0 + (i - (pages - 1) / 2.0) * 18;
            p.setBrush(i == page ? Theme::Highlight() : Theme::InkSoft());
            p.drawEllipse(QPointF(x, area.bottom() + 22), i == page ? 5 : 3.5, i == page ? 5 : 3.5);
        }
        const auto arrow = [&](bool left, bool enabled) {
            const qreal cx = left ? area.left() / 2 : (width() + area.right()) / 2;
            const qreal cy = area.center().y();
            QPainterPath tri;
            const qreal s = 14;
            if (left) {
                tri.moveTo(cx + s / 2, cy - s);
                tri.lineTo(cx - s / 2, cy);
                tri.lineTo(cx + s / 2, cy + s);
            } else {
                tri.moveTo(cx - s / 2, cy - s);
                tri.lineTo(cx + s / 2, cy);
                tri.lineTo(cx - s / 2, cy + s);
            }
            p.setPen(QPen(enabled ? Theme::Highlight() : Theme::Placeholder(), 4, Qt::SolidLine,
                          Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(tri);
        };
        arrow(true, page > 0);
        arrow(false, page < pages - 1);
    }

    // Bottom bar: a wide glass shelf with the clock in the middle.
    const QRectF bar = BarArea();
    QPainterPath shelf;
    shelf.moveTo(bar.left(), bar.top() + 22);
    shelf.cubicTo(bar.width() * 0.3, bar.top() + 22, bar.width() * 0.35, bar.top(),
                  bar.center().x(), bar.top());
    shelf.cubicTo(bar.width() * 0.65, bar.top(), bar.width() * 0.7, bar.top() + 22, bar.right(),
                  bar.top() + 22);
    shelf.lineTo(bar.bottomRight());
    shelf.lineTo(bar.bottomLeft());
    shelf.closeSubpath();
    p.fillPath(shelf, Theme::Glass());
    p.setPen(QPen(Theme::GlassEdge(), 1.5));
    p.drawPath(shelf);

    const QDateTime now = QDateTime::currentDateTime();
    p.setPen(Theme::Ink());
    p.setFont(Spotlight::Font(30, 700));
    p.drawText(QRectF(bar.center().x() - 160, bar.top() + 22, 320, 40), Qt::AlignCenter,
               QLocale().toString(now.time(), QLocale::ShortFormat));
    p.setPen(Theme::InkSoft());
    p.setFont(Spotlight::Font(14, 600));
    p.drawText(QRectF(bar.center().x() - 160, bar.top() + 62, 320, 24), Qt::AlignCenter,
               QLocale().toString(now.date(), QStringLiteral("ddd d MMM")));

    for (int i = 0; i < static_cast<int>(BarButton::Count); ++i) {
        const QRectF r = BarButtonRect(i);
        const bool focus = i == bar_selected;
        const QColor bar_focus =
            focus_player >= 0 ? Theme::PlayerColor(focus_player) : Theme::Highlight();
        Theme::PaintGlass(p, r, r.height() / 2, Theme::Glass(),
                          focus ? bar_focus : Theme::GlassEdge(), focus ? 3.0 : 1.5);
        p.setPen(focus ? Theme::Ink() : Theme::InkSoft());
        p.setFont(Spotlight::Font(15, 650));
        p.drawText(r, Qt::AlignCenter, BarLabel(i));
    }
}

// ----- Banner -----

Banner::Banner(const Tile& tile_, bool suspended_, const QImage& frame_, const QString& playtime,
               QWidget* parent)
    : QWidget(parent), tile(tile_), suspended(suspended_), frame(frame_),
      playtime_text(playtime) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    intro.setStartValue(0.0);
    intro.setEndValue(1.0);
    intro.setDuration(260);
    intro.setEasingCurve(QEasingCurve::OutCubic);
    connect(&intro, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    intro.start();
    // A slow drift of the art gives the banner its gentle motion.
    drift.setStartValue(0.0);
    drift.setEndValue(1.0);
    drift.setDuration(16000);
    drift.setLoopCount(-1);
    connect(&drift, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    drift.start();
    connect(&Spotlight::HeroArt::Instance(), &Spotlight::HeroArt::Ready, this,
            qOverload<>(&QWidget::update));
}

QList<Banner::Button> Banner::Buttons() const {
    if (suspended) {
        return {Button::Play, Button::Close, Button::Settings, Button::Back};
    }
    return {Button::Play, Button::Settings, Button::Back};
}

QRectF Banner::ButtonRect(int index) const {
    const auto count = Buttons().size();
    const qreal w = std::clamp(width() * 0.16, 150.0, 260.0);
    const qreal h = 68;
    const qreal gap = 20;
    const qreal total = w * count + gap * (count - 1);
    const qreal left = (width() - total) / 2;
    return QRectF(left + index * (w + gap), height() - h - std::max(48.0, height() * 0.08), w, h);
}

int Banner::ButtonAt(QPoint position) const {
    for (int i = 0; i < Buttons().size(); ++i) {
        if (ButtonRect(i).contains(position)) {
            return i;
        }
    }
    return -1;
}

void Banner::PointerHover(QPoint position) {
    if (const int b = ButtonAt(position); b >= 0 && b != selected) {
        selected = b;
        update();
    }
}

void Banner::PointerPress(QPoint position) {
    if (const int b = ButtonAt(position); b >= 0) {
        Press(b);
    }
}

void Banner::Press(int index) {
    const auto buttons = Buttons();
    if (index < 0 || index >= buttons.size()) {
        return;
    }
    switch (buttons[index]) {
    case Button::Play:
        if (suspended) {
            emit ResumeRequested();
        } else {
            emit PlayRequested();
        }
        break;
    case Button::Close:
        emit CloseGameRequested();
        break;
    case Button::Settings:
        emit SettingsRequested();
        break;
    case Button::Back:
        emit BackRequested();
        break;
    }
}

void Banner::keyPressEvent(QKeyEvent* event) {
    const int count = static_cast<int>(Buttons().size());
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Backtab:
        selected = (selected + count - 1) % count;
        update();
        break;
    case Qt::Key_Right:
    case Qt::Key_Tab:
        selected = (selected + 1) % count;
        update();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        Press(selected);
        break;
    case Qt::Key_Escape:
    case Qt::Key_Backspace:
        emit BackRequested();
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void Banner::mouseMoveEvent(QMouseEvent* event) {
    const int b = ButtonAt(event->position().toPoint());
    setCursor(b >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    PointerHover(event->position().toPoint());
}

void Banner::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        PointerPress(event->position().toPoint());
    } else if (event->button() == Qt::RightButton || event->button() == Qt::BackButton) {
        emit BackRequested();
    }
}

void Banner::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    Theme::PaintBackdrop(p, rect());
    const qreal t = intro.state() == QAbstractAnimation::Running ? intro.currentValue().toReal() : 1.0;
    const qreal d = drift.currentValue().toReal();

    // The art panel: wide, rounded, sliding up into place, with a slow side-to-side drift.
    const qreal margin = std::max(40.0, width() * 0.07);
    QRectF art(margin, 48 + (1 - t) * 40, width() - 2 * margin, height() * 0.56);
    p.setOpacity(t);
    Theme::PaintGlass(p, art, 26, Theme::Glass(), suspended ? Theme::PlayerColor(0) : Theme::GlassEdge(),
                      suspended ? 3 : 1.5);
    const qreal sway = std::sin(d * 2 * std::numbers::pi) * art.width() * 0.015;
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(art.adjusted(10, 10, -10, -10), 18, 18);
    p.setClipPath(clip);
    const QRectF inner = art.adjusted(10, 10, -10, -10);
    PaintTileArt(p, inner.adjusted(-30 + sway, 0, 30 + sway, 0), tile, 0, frame);
    p.restore();

    // Title and playtime.
    p.setPen(Theme::Ink());
    p.setFont(Spotlight::Font(34, 750));
    const QRectF title(margin, art.bottom() + 20, width() - 2 * margin, 48);
    p.drawText(title, Qt::AlignHCenter | Qt::AlignVCenter,
               p.fontMetrics().elidedText(tile.title, Qt::ElideRight, static_cast<int>(title.width())));
    QString detail = playtime_text;
    if (suspended) {
        detail = detail.isEmpty() ? tr("Suspended") : tr("Suspended · %1").arg(detail);
    }
    if (!detail.isEmpty()) {
        p.setPen(Theme::InkSoft());
        p.setFont(Spotlight::Font(16, 600));
        p.drawText(QRectF(margin, title.bottom() + 2, width() - 2 * margin, 28), Qt::AlignCenter,
                   detail);
    }

    // Buttons.
    const auto buttons = Buttons();
    for (int i = 0; i < buttons.size(); ++i) {
        const QRectF r = ButtonRect(i);
        const bool focus = i == selected;
        const bool primary = buttons[i] == Button::Play;
        QColor fill = Theme::Glass();
        if (primary) {
            fill = Theme::Highlight();
            fill.setAlpha(focus ? 255 : 210);
        }
        Theme::PaintGlass(p, r, r.height() / 2, fill, focus ? Theme::Ink() : Theme::GlassEdge(),
                          focus ? 3.0 : 1.5);
        QString label;
        switch (buttons[i]) {
        case Button::Play:
            label = suspended ? tr("Resume") : tr("Play");
            break;
        case Button::Close:
            label = tr("Close game");
            break;
        case Button::Settings:
            label = tr("Settings");
            break;
        case Button::Back:
            label = tr("Back");
            break;
        }
        p.setPen(primary ? QColor(Qt::white) : Theme::Ink());
        p.setFont(Spotlight::Font(18, 700));
        p.drawText(r, Qt::AlignCenter, label);
    }
    p.setOpacity(1.0);
}

} // namespace Channel
