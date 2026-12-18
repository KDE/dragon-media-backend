/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <DragonReplayGainTags>

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <chrono>

class DragonPlayer;
class DragonSourceOptions;

class DragonPlaylist : public QObject
{
    Q_OBJECT

public:
    /*!
     * One playlist entry: the playable URL plus the metadata shown for
     * it. Titles start as placeholders ("Track 3", the file name) or
     * TagLib metadata for local files, and can be updated in place (for
     * example when a CDDB lookup lands) without touching the URL, so a
     * title update mid-playback cannot disturb the gapless queue.
     */
    struct Entry {
        QUrl url;
        QString title;
        QString artist;
        QString album;
        std::chrono::milliseconds duration{};
        DragonReplayGainTags replayGain;
    };

    explicit DragonPlaylist(DragonPlayer *player, QObject *parent = nullptr);

    void addTrack(const QUrl &url);
    void addTracks(const QList<QUrl> &urls);
    void addEntries(const QList<Entry> &entries);
    void clear();
    void removeTrack(int index);

    void setEntryMetadata(int index, const QString &title, const QString &artist);

    [[nodiscard]] QList<QUrl> tracks() const;
    [[nodiscard]] QList<Entry> entries() const;
    [[nodiscard]] Entry entryAt(int index) const;
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] int count() const;
    [[nodiscard]] QUrl trackAt(int index) const;

    [[nodiscard]] bool gaplessEnabled() const;
    void setGaplessEnabled(bool enabled);

    [[nodiscard]] std::chrono::milliseconds crossfadeDuration() const;
    void setCrossfadeDuration(std::chrono::milliseconds duration);

    void playNext();
    void playPrevious();
    void setCurrentIndex(int index);

Q_SIGNALS:
    void currentIndexChanged(int index);
    void tracksChanged();
    void entryMetadataChanged(int index);
    void gaplessEnabledChanged(bool enabled);
    void crossfadeDurationChanged(std::chrono::milliseconds duration);

private:
    [[nodiscard]] static Entry entryFromUrl(const QUrl &url);
    [[nodiscard]] DragonSourceOptions sourceOptionsFor(const Entry &entry, bool withCrossfade) const;
    void updatePlayerQueue();
    void syncIndexFromPlayer();

    DragonPlayer *m_player = nullptr;
    QList<Entry> m_tracks;
    int m_currentIndex = -1;
    bool m_gaplessEnabled = true;
    std::chrono::milliseconds m_crossfadeDuration{std::chrono::seconds{2}};
};
