/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "replaygaindialog.h"

#include <DragonFftFrame>
#include <DragonIcyMetadata>
#include <QHash>
#include <QMainWindow>
#include <QUrl>

#include <chrono>

#include <QCoroTask>

class DragonCdToc;
class DragonCdTocReader;
class DragonPlayer;
class DragonPlaylist;
class DragonVisualizer;
class DragonSpectrogram;
class QAction;
class QCheckBox;
class QPushButton;
class QSlider;
class QLabel;
class QListWidget;
class QLCDNumber;
class QComboBox;
class Diagnostics;
class DragonSpectrumAnalyzer;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private Q_SLOTS:
    void openFile();
    void openMultipleFiles();
    void addNetworkUrl();
    void clearPlaylist();
    void playKexp();
    void playLandSong();
    void playCd();
    void playPlaylistItem(int index);
    void updatePlaybackState();
    void updatePosition(std::chrono::milliseconds position);
    void updateDuration(std::chrono::milliseconds duration);
    void setPositionFromSlider();
    void setVolumeFromSlider(int value);
    void updateStatus();
    void updatePlaylistCurrentIndex(int index);
    void updateEntryMetadata(int index);
    void updateFftFrame(const DragonFftFrame &frame);
    void updateIcyMetadata(const DragonIcyMetadata &metadata);
    void changeAudioSink(int index);
    void toggleReplayGain(bool enabled);
    void openReplayGainSettings();

private:
    void setupUi();
    void connectPlayer();
    void loadReplayGainSettings();
    void saveReplayGainSettings(const ReplayGainSettings &settings) const;
    [[nodiscard]] ReplayGainSettings currentReplayGainSettings() const;
    void applyReplayGainSettings(const ReplayGainSettings &settings);
    void updateReplayGainUi();
    void updateReplayGainStatus();
    void refreshPlaylistItems();

    void startCddbLookup(const DragonCdToc &toc);

    [[nodiscard]] QString entryLabel(int index) const;
    [[nodiscard]] QString entryToolTip(int index) const;

    bool eventFilter(QObject *obj, QEvent *event) override;

    [[nodiscard]] static QString formatTime(std::chrono::milliseconds position);

    DragonPlayer *m_player = nullptr;
    DragonPlaylist *m_playlist = nullptr;
    DragonVisualizer *m_visualizer = nullptr;
    DragonSpectrogram *m_spectrogram = nullptr;

    QPushButton *m_playButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QPushButton *m_pauseButton = nullptr;
    QPushButton *m_nextButton = nullptr;
    QPushButton *m_prevButton = nullptr;
    QPushButton *m_kexpButton = nullptr;
    QPushButton *m_playLandSongButton = nullptr;
    QPushButton *m_playCdButton = nullptr;

    QSlider *m_seekSlider = nullptr;
    QLabel *m_timeLabel = nullptr;

    QSlider *m_volumeSlider = nullptr;
    QSlider *m_crossfadeSlider = nullptr;
    QLabel *m_crossfadeValueLabel = nullptr;
    QSlider *m_fadeOutSlider = nullptr;
    QLabel *m_fadeOutValueLabel = nullptr;

    QCheckBox *m_replayGainCheckBox = nullptr;
    QPushButton *m_replayGainSettingsButton = nullptr;
    DragonReplayGain::Mode m_lastActiveReplayGainMode = DragonReplayGain::Mode::Track;

    QCheckBox *m_fftCheckBox = nullptr;

    QAction *m_gaplessAction = nullptr;

    QListWidget *m_playlistWidget = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_replayGainStatusLabel = nullptr;

    QLCDNumber *m_sdlµsDiagLabel = nullptr;
    QLCDNumber *m_decodeDiagLabel = nullptr;
    QLCDNumber *m_fftDiagLabel = nullptr;
    QLCDNumber *m_underrunDiagLabel = nullptr;
    QLabel *m_sdlµsLabel = nullptr;
    QLabel *m_decodeLabel = nullptr;
    QLabel *m_fftLabel = nullptr;
    QLabel *m_underrunLabel = nullptr;

    bool m_seeking = false;
    std::chrono::milliseconds m_duration{};
    DragonIcyMetadata m_lastIcyMetadata;

    QComboBox *m_sinkComboBox = nullptr;
    QList<QMetaObject::Connection> m_playerConnections;
    Diagnostics *m_diagnostics = nullptr;
    DragonSpectrumAnalyzer *m_spectrumAnalyzer = nullptr;

    DragonCdTocReader *m_cdTocReader = nullptr;
    QHash<QUrl, int> m_cdTrackNumberByUrl;
    QThread *m_cddbThread = nullptr;
    QCoro::Task<void> m_cddbTask;
    QCoro::Task<void> runCddbLookup(const QList<quint32> &offsets);
};
