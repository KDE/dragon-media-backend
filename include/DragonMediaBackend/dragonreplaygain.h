/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class DragonPlayer;
class DragonPlayerPrivate;
class DragonReplayGainPrivate;

namespace ReplayGain
{
struct Settings;
}

/*!
 * \class DragonReplayGain
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonReplayGain
 *
 * \brief ReplayGain 2.0 loudness normalization controls for a \l DragonPlayer.
 *
 * DragonReplayGain exposes the player-wide ReplayGain 2.0 policy: normalization
 * \l mode (Off, Track, or Album), \l preampDb for tagged tracks,
 * \l fallbackGainDb for untagged tracks, and peak-based \l preventClipping.
 * It is created and owned by \l DragonPlayer and accessed through
 * \l [cpp] DragonPlayer::replayGain.
 *
 * Per-track ReplayGain 2.0 tag metadata (track/album gain and peak) is
 * supplied per source via \l DragonSourceOptions::replayGain. Changes to any
 * DragonReplayGain property take effect live on the currently playing audio
 * without restarting playback.
 *
 * \sa DragonPlayer::replayGain, DragonReplayGainTags, DragonSourceOptions
 */

/*!
 * \qmltype DragonReplayGain
 * \nativetype DragonReplayGain
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief ReplayGain 2.0 loudness normalization controls for a \l DragonPlayer.
 *
 * This type cannot be instantiated from QML. Instances are created and owned
 * by \l DragonPlayer, and accessed through its \l {DragonPlayer::replayGain}{replayGain}
 * grouped property:
 *
 * \qml
 * DragonPlayer {
 *     id: player
 *     replayGain.mode: DragonReplayGain.Album
 *     replayGain.preampDb: 0.0
 *     replayGain.fallbackGainDb: -3.0
 *     replayGain.preventClipping: true
 * }
 * \endqml
 *
 * Changes take effect immediately on the currently playing track.
 *
 * \sa DragonPlayer::replayGain, dragonReplayGainTags, dragonSourceOptions
 */

class DRAGONMEDIABACKEND_EXPORT DragonReplayGain : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(DragonReplayGain)
    QML_UNCREATABLE("Instances are created and owned by DragonPlayer")

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonReplayGain::mode
     *
     * The ReplayGain 2.0 normalization mode: \c DragonReplayGain.Off
     * (default), \c DragonReplayGain.Track, or \c DragonReplayGain.Album.
     */

    /*!
     * \property DragonReplayGain::mode
     *
     * The ReplayGain 2.0 normalization mode. Defaults to \c Mode::Off.
     */
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::DragonReplayGain::preampDb
     *
     * Additional gain in dB applied to tracks that have ReplayGain tags.
     * Defaults to \c 0.0.
     */

    /*!
     * \property DragonReplayGain::preampDb
     *
     * Additional gain in dB applied to tracks that have ReplayGain tags.
     * Defaults to \c 0.0.
     */
    Q_PROPERTY(double preampDb READ preampDb WRITE setPreampDb NOTIFY preampDbChanged FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::DragonReplayGain::fallbackGainDb
     *
     * Gain in dB applied to tracks without ReplayGain tags when \l mode is
     * not \c Off. Defaults to \c 0.0.
     */

    /*!
     * \property DragonReplayGain::fallbackGainDb
     *
     * Gain in dB applied to tracks without ReplayGain tags when \l mode is
     * not \c Off. Defaults to \c 0.0.
     */
    Q_PROPERTY(double fallbackGainDb READ fallbackGainDb WRITE setFallbackGainDb NOTIFY fallbackGainDbChanged FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::DragonReplayGain::preventClipping
     *
     * Whether peak-based clipping prevention caps the applied gain so the
     * projected peak does not exceed \c 1.0 (\c {0 dBFS}). Defaults to \c true.
     */

    /*!
     * \property DragonReplayGain::preventClipping
     *
     * Whether peak-based clipping prevention caps the applied gain so the
     * projected peak does not exceed \c 1.0 (\c {0 dBFS}). Defaults to \c true.
     */
    Q_PROPERTY(bool preventClipping READ preventClipping WRITE setPreventClipping NOTIFY preventClippingChanged FINAL)

public:
    /*!
     * \enum DragonReplayGain::Mode
     *
     * Selects how ReplayGain 2.0 loudness normalization is applied.
     *
     * \value Off
     *        ReplayGain normalization is disabled (unity gain).
     * \value Track
     *        Prefer track gain (falling back to album gain, then
     *        \l fallbackGainDb when untagged).
     * \value Album
     *        Prefer album gain (falling back to track gain, then
     *        \l fallbackGainDb when untagged).
     */
    enum class Mode {
        Off,
        Track,
        Album,
    };
    Q_ENUM(Mode)

    /*!
     * Returns the ReplayGain 2.0 normalization mode.
     */
    [[nodiscard]] Mode mode() const;

    /*!
     * Returns the preamp gain in dB applied to tracks with ReplayGain tags.
     */
    [[nodiscard]] double preampDb() const;

    /*!
     * Returns the fallback gain in dB applied to tracks without ReplayGain
     * tags when \l mode is active.
     */
    [[nodiscard]] double fallbackGainDb() const;

    /*!
     * Returns whether peak-based clipping prevention is enabled.
     */
    [[nodiscard]] bool preventClipping() const;

public Q_SLOTS:
    /*!
     * Sets the ReplayGain 2.0 normalization mode to \a mode.
     */
    void setMode(DragonReplayGain::Mode mode);

    /*!
     * Sets the preamp gain in dB applied to tracks with ReplayGain tags to
     * \a preampDb. Non-finite values are treated as \c 0.0.
     */
    void setPreampDb(double preampDb);

    /*!
     * Sets the fallback gain in dB for untagged tracks to \a fallbackGainDb.
     * Non-finite values are treated as \c 0.0.
     */
    void setFallbackGainDb(double fallbackGainDb);

    /*!
     * Sets whether peak-based clipping prevention is enabled to \a prevent.
     */
    void setPreventClipping(bool prevent);

Q_SIGNALS:
    /*!
     * Emitted when the normalization mode changes to \a mode.
     */
    void modeChanged(DragonReplayGain::Mode mode);

    /*!
     * Emitted when the preamp gain changes to \a preampDb.
     */
    void preampDbChanged(double preampDb);

    /*!
     * Emitted when the fallback gain changes to \a fallbackGainDb.
     */
    void fallbackGainDbChanged(double fallbackGainDb);

    /*!
     * Emitted when clipping prevention changes to \a preventClipping.
     */
    void preventClippingChanged(bool preventClipping);

private:
    explicit DragonReplayGain(DragonPlayer *parent);
    ~DragonReplayGain() override;
    friend class DragonPlayer;
    friend class DragonPlayerPrivate;

    [[nodiscard]] ReplayGain::Settings snapshot() const;

    std::unique_ptr<DragonReplayGainPrivate> d;
};
