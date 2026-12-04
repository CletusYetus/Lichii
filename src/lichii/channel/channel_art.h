// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>

#include "common/common_types.h"

class QMovie;
class QPainter;
class QWidget;
class QRectF;

// Pictures for the Channel pages beyond the library's own: moving icons and banners (GIF or
// animated WebP) and a custom background, kept under <user>/artwork/channel.
namespace Channel::Art {

enum class Slot { Icon, Banner };

// Reads a picture of any size Qt can open, scaled down to fit `fit`. Null when unreadable.
QImage Load(const QString& path, QSize fit);
// True for a file with more than one frame.
bool IsAnimated(const QString& path);
// The file dialog filter for pictures, GIFs included.
QString Filter();
// For a picture over 8 MiB or bigger than 4K (3840 x 2160), asks whether to go on with it.
// True to continue (and for any smaller picture), false when Back is pressed.
bool ConfirmLarge(QWidget* parent, const QString& path);

// The moving picture saved for a game, or an empty string.
QString AnimatedPath(u64 program_id, Slot slot);
// Copies a moving picture for the game; replaces any earlier one.
bool SetAnimated(u64 program_id, Slot slot, const QString& source);
void ClearAnimated(u64 program_id, Slot slot);

// The music file set for a game, played on the Channel home while its tile is chosen; or an
// empty string.
QString MusicPath(u64 program_id);
// Copies a music file (MP3, WAV, WMA, M4A) for the game; replaces any earlier one.
bool SetMusic(u64 program_id, const QString& source);
void ClearMusic(u64 program_id);
// The music file chosen for the Channel home instead of Lichii's own ambience; empty for none.
QString MenuMusicPath();
bool SetMenuMusic(const QString& source);
void ClearMenuMusic();
// The file dialog filter for music files.
QString MusicFilter();

// The font uploaded for the Channel pages (TTF or OTF), or an empty string.
QString FontPath();
// The family of that font once loaded, or an empty string for Lichii's own.
QString FontFamily();
bool SetFont(const QString& source);
void ClearFont();

// The tile order the player arranged by hand (game paths), or empty for none.
QStringList CustomOrder();
void SetCustomOrder(const QStringList& paths);

// The custom Channel background, or an empty string.
QString BackgroundPath();
bool SetBackground(const QString& source);
void ClearBackground();

// Plays the moving pictures while the Channel home shows and hands out their current frames.
class Player final : public QObject {
    Q_OBJECT

public:
    static Player& Instance();

    // The current frame of the game's moving picture; null when it has none.
    QImage Icon(u64 program_id);
    QImage Banner(u64 program_id);
    // The custom background as it looks now; null when none is set.
    QImage Background();
    // Moving pictures only play while something shows them.
    void SetActive(bool active);
    // Reads the files again after they changed.
    void Reload();

signals:
    void FrameChanged();

private:
    struct Entry {
        std::unique_ptr<QMovie> movie;
        QImage still;
        bool missing = true;
    };

    explicit Player(QObject* parent);
    ~Player() override;
    Entry& Find(const QString& key, const QString& path, int max_side);
    QImage FrameOf(Entry& entry) const;

    QHash<QString, std::shared_ptr<Entry>> entries;
    bool active = false;
};

// Paints the Channel backdrop: the custom background when one is set, under a wash that keeps
// the tiles and text easy to read; the plain Channel backdrop otherwise.
void PaintBackdrop(QPainter& painter, const QRectF& area);

} // namespace Channel::Art
