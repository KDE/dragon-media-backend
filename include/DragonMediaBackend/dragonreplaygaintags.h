/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

#include <QMetaType>
#include <QSharedDataPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

class DragonReplayGainTagsPrivate;

/*!
 * \class DragonReplayGainTags
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonReplayGainTags
 *
 * \brief Per-track ReplayGain 2.0 tag metadata.
 *
 * Dragon Media Backend relies on the application to supply ReplayGain 2.0 data
 * for a given track. Use a library like \l {https://taglib.org}{TagLib} to read
 * ReplayGain 2 tags.
 *
 * \sa DragonSourceOptions, DragonReplayGain
 */

/*!
 * \qmlvaluetype dragonReplayGainTags
 * \nativetype DragonReplayGainTags
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Per-track ReplayGain 2.0 tag metadata for \l dragonSourceOptions.
 *
 * dragonReplayGainTags carries a track's ReplayGain 2.0 gain and peak values
 * passed inside \l dragonSourceOptions::replayGain:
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
 * \sa dragonSourceOptions, DragonReplayGain
 */

class DRAGONMEDIABACKEND_EXPORT DragonReplayGainTags
{
    Q_GADGET
    QML_VALUE_TYPE(dragonReplayGainTags)
    QML_STRUCTURED_VALUE

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::dragonReplayGainTags::trackGainDb
     *
     * Track ReplayGain value in dB relative to \c -18.0 LUFS, or \c NaN
     * when not available. Assigning \c undefined or \c NaN clears the value.
     */

    /*!
     * \property DragonReplayGainTags::trackGainDb
     *
     * Track ReplayGain value in dB relative to \c -18.0 LUFS, or \c NaN
     * when unset.
     */
    Q_PROPERTY(double trackGainDb READ trackGainDbProperty WRITE setTrackGainDbProperty RESET resetTrackGainDb FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::dragonReplayGainTags::trackPeak
     *
     * Track linear peak amplitude (\c 1.0 = \c {0 dBFS}), or \c NaN
     * when not available. Assigning \c undefined or \c NaN clears the value.
     */

    /*!
     * \property DragonReplayGainTags::trackPeak
     *
     * Track linear peak amplitude (\c 1.0 = \c {0 dBFS}), or \c NaN
     * when unset.
     */
    Q_PROPERTY(double trackPeak READ trackPeakProperty WRITE setTrackPeakProperty RESET resetTrackPeak FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::dragonReplayGainTags::albumGainDb
     *
     * Album ReplayGain value in dB relative to \c -18.0 LUFS, or \c NaN
     * when not available. Assigning \c undefined or \c NaN clears the value.
     */

    /*!
     * \property DragonReplayGainTags::albumGainDb
     *
     * Album ReplayGain value in dB relative to \c -18.0 LUFS, or \c NaN
     * when unset.
     */
    Q_PROPERTY(double albumGainDb READ albumGainDbProperty WRITE setAlbumGainDbProperty RESET resetAlbumGainDb FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::dragonReplayGainTags::albumPeak
     *
     * Album linear peak amplitude (\c 1.0 = \c {0 dBFS}), or \c NaN
     * when not available. Assigning \c undefined or \c NaN clears the value.
     */

    /*!
     * \property DragonReplayGainTags::albumPeak
     *
     * Album linear peak amplitude (\c 1.0 = \c {0 dBFS}), or \c NaN
     * when unset.
     */
    Q_PROPERTY(double albumPeak READ albumPeakProperty WRITE setAlbumPeakProperty RESET resetAlbumPeak FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::dragonReplayGainTags::empty
     *
     * \c true when none of the track or album gain/peak fields are set.
     */

    /*!
     * \property DragonReplayGainTags::empty
     *
     * \c true when none of the track or album gain/peak fields are set.
     */
    Q_PROPERTY(bool empty READ isEmpty FINAL)

public:
    /*!
     * Constructs empty ReplayGain tags with all fields unset.
     */
    DragonReplayGainTags();

    /*!
     * Copies \a other. The underlying data is implicitly shared.
     */
    DragonReplayGainTags(const DragonReplayGainTags &other);

    /*!
     * Move-constructs from \a other.
     */
    DragonReplayGainTags(DragonReplayGainTags &&other) noexcept;

    /*!
     * Destroys the tags.
     */
    ~DragonReplayGainTags();

    /*!
     * Assigns \a other to this object. The underlying data is implicitly
     * shared.
     */
    DragonReplayGainTags &operator=(const DragonReplayGainTags &other);

    /*!
     * Move-assigns \a other to this object.
     */
    DragonReplayGainTags &operator=(DragonReplayGainTags &&other) noexcept;

    /*!
     * Returns \c true if \a other has the same tag values.
     */
    [[nodiscard]] bool operator==(const DragonReplayGainTags &other) const;

    /*!
     * Returns \c true if no track or album gain or peak values are set.
     */
    [[nodiscard]] bool isEmpty() const;

    /*!
     * Returns the track ReplayGain value in dB relative to \c -18.0 LUFS,
     * or \c std::nullopt if unset.
     */
    [[nodiscard]] std::optional<double> trackGainDb() const;

    /*!
     * Sets the track ReplayGain value to \a gainDb (in dB relative to
     * \c -18.0 LUFS). Non-finite values are treated as \c std::nullopt.
     */
    void setTrackGainDb(std::optional<double> gainDb);

    /*!
     * Returns the track linear peak amplitude (\c 1.0 = \c {0 dBFS}),
     * or \c std::nullopt if unset.
     */
    [[nodiscard]] std::optional<double> trackPeak() const;

    /*!
     * Sets the track linear peak amplitude to \a peak. Non-finite or negative
     * values are treated as \c std::nullopt.
     */
    void setTrackPeak(std::optional<double> peak);

    /*!
     * Returns the album ReplayGain value in dB relative to \c -18.0 LUFS,
     * or \c std::nullopt if unset.
     */
    [[nodiscard]] std::optional<double> albumGainDb() const;

    /*!
     * Sets the album ReplayGain value to \a gainDb (in dB relative to
     * \c -18.0 LUFS). Non-finite values are treated as \c std::nullopt.
     */
    void setAlbumGainDb(std::optional<double> gainDb);

    /*!
     * Returns the album linear peak amplitude (\c 1.0 = \c {0 dBFS}),
     * or \c std::nullopt if unset.
     */
    [[nodiscard]] std::optional<double> albumPeak() const;

    /*!
     * Sets the album linear peak amplitude to \a peak. Non-finite or negative
     * values are treated as \c std::nullopt.
     */
    void setAlbumPeak(std::optional<double> peak);

private:
    [[nodiscard]] double trackGainDbProperty() const;
    void setTrackGainDbProperty(double value);
    void resetTrackGainDb();
    [[nodiscard]] double trackPeakProperty() const;
    void setTrackPeakProperty(double value);
    void resetTrackPeak();
    [[nodiscard]] double albumGainDbProperty() const;
    void setAlbumGainDbProperty(double value);
    void resetAlbumGainDb();
    [[nodiscard]] double albumPeakProperty() const;
    void setAlbumPeakProperty(double value);
    void resetAlbumPeak();

    QSharedDataPointer<DragonReplayGainTagsPrivate> d;
};

Q_DECLARE_METATYPE(DragonReplayGainTags)
