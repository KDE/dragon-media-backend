/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"
#include "dragonreplaygaintags.h"

#include <QMetaType>
#include <QSharedDataPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <cstdint>
#include <limits>

class DragonSourceOptionsPrivate;

/*!
 * \class DragonSourceOptions
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonSourceOptions
 *
 * \brief Per-source playback options, including crossfade duration and
 *        per-track ReplayGain 2.0 tag metadata.
 *
 * DragonSourceOptions is passed to
 * \l [cpp] DragonPlayer::setSource(const QUrl &, const DragonSourceOptions &)
 * and \l [cpp] DragonPlayer::setNextSource(const QUrl &, const DragonSourceOptions &)
 * to request an overlapped crossfade and/or supply ReplayGain 2.0 tag metadata
 * for a track.
 *
 * Player-wide ReplayGain 2.0 policy (mode, preamp, fallback gain, and clipping
 * prevention) is configured on \l DragonPlayer::replayGain and applies live to
 * the currently playing track.
 *
 * The class is implicitly shared, so copying one is cheap. Calling any setter
 * detaches the shared data, following copy-on-write semantics.
 *
 * \sa DragonReplayGainTags, DragonReplayGain, DragonPlayer::source, DragonPlayer::nextSource
 */

/*!
 * \qmlvaluetype dragonSourceOptions
 * \nativetype DragonSourceOptions
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Per-source playback options for \l DragonPlayer::setSource and
 *        \l DragonPlayer::setNextSource.
 *
 * dragonSourceOptions carries the crossfade duration and per-track
 * \l dragonReplayGainTags metadata used when switching to a track:
 *
 * \qml
 * player.setSource(nextUrl, {
 *     crossfadeDuration: { milliseconds: 1500 },
 *     replayGain: {
 *         trackGainDb: -7.42,
 *         trackPeak: 0.988553,
 *         albumGainDb: -6.80,
 *         albumPeak: 1.0
 *     }
 * })
 * \endqml
 *
 * \sa dragonReplayGainTags, DragonReplayGain
 */

class DRAGONMEDIABACKEND_EXPORT DragonSourceOptions
{
    Q_GADGET
    QML_VALUE_TYPE(dragonSourceOptions)
    QML_STRUCTURED_VALUE

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::dragonSourceOptions::crossfadeDuration
     *
     * How long the crossfade between tracks takes. Clamped to
     * \c [0, 65535] milliseconds.
     */

    /*!
     * \property DragonSourceOptions::crossfadeDuration
     *
     * How long the crossfade between tracks takes. Clamped to
     * \c [0ms, MAX_CROSSFADE_DURATION] (\c 65,535 ms).
     */
    Q_PROPERTY(std::chrono::milliseconds crossfadeDuration READ crossfadeDuration WRITE setCrossfadeDuration FINAL)

    /*!
     * \qmlproperty dragonReplayGainTags org.kde.dragonmediabackend::dragonSourceOptions::replayGain
     *
     * The per-track ReplayGain 2.0 gain and peak metadata for this source.
     */

    /*!
     * \property DragonSourceOptions::replayGain
     *
     * The per-track ReplayGain 2.0 gain and peak metadata for this source.
     */
    Q_PROPERTY(DragonReplayGainTags replayGain READ replayGain WRITE setReplayGain FINAL)

public:
    /*!
     * Maximum supported crossfade duration (\c 65,535 ms).
     */
    static constexpr std::chrono::milliseconds MAX_CROSSFADE_DURATION{std::numeric_limits<std::uint16_t>::max()};

    /*!
     * Constructs default options (no crossfade, empty ReplayGain tags).
     */
    DragonSourceOptions();

    /*!
     * Copies \a other. The underlying data is implicitly shared.
     */
    DragonSourceOptions(const DragonSourceOptions &other);

    /*!
     * Move-constructs from \a other.
     */
    DragonSourceOptions(DragonSourceOptions &&other) noexcept;

    /*!
     * Destroys the options.
     */
    ~DragonSourceOptions();

    /*!
     * Assigns \a other to this object. The underlying data is implicitly
     * shared.
     */
    DragonSourceOptions &operator=(const DragonSourceOptions &other);

    /*!
     * Move-assigns \a other to this object.
     */
    DragonSourceOptions &operator=(DragonSourceOptions &&other) noexcept;

    /*!
     * Returns \c true if \a other has the same options.
     */
    [[nodiscard]] bool operator==(const DragonSourceOptions &other) const;

    /*!
     * Returns the crossfade duration.
     */
    [[nodiscard]] std::chrono::milliseconds crossfadeDuration() const;

    /*!
     * Sets the crossfade duration to \a duration. Values are clamped to
     * \c [0ms, MAX_CROSSFADE_DURATION] (\c 65,535 ms).
     */
    void setCrossfadeDuration(std::chrono::milliseconds duration);

    /*!
     * Returns the per-track ReplayGain 2.0 tag metadata.
     */
    [[nodiscard]] DragonReplayGainTags replayGain() const;

    /*!
     * Sets the per-track ReplayGain 2.0 tag metadata to \a tags.
     */
    void setReplayGain(const DragonReplayGainTags &tags);

private:
    QSharedDataPointer<DragonSourceOptionsPrivate> d;
};

Q_DECLARE_METATYPE(DragonSourceOptions)
