/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonfftchannel.h"
#include "dragonmediabackend_export.h"
#include "dragonspectrumanalyzer.h"

#include <QList>
#include <QMetaType>
#include <QSharedDataPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <cstddef>
#include <span>

class DragonFftFramePrivate;

/*!
 * \class DragonFftFrame
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonFftFrame
 *
 * \brief Value object holding one FFT visualization frame.
 *
 * A DragonFftFrame carries the frequency magnitudes computed by the
 * visualization pipeline for a single point in time: either 1 channel
 * (Mono) or 2 channels (Stereo: left at index 0, right at index 1) of
 * \l DragonFftChannel data, along with the timestamp of the audio they
 * were computed from.
 *
 * Instances are emitted by \l DragonSpectrumAnalyzer through its
 * frameReady() signal at roughly 60fps while visualization is active.
 *
 * The frame is implicitly shared, so copying one is cheap.
 *
 * \sa DragonFftChannel, DragonSpectrumAnalyzer
 */

/*!
 * \qmlvaluetype dragonFftFrame
 * \nativetype DragonFftFrame
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Immutable snapshot of one FFT visualization frame.
 *
 * A \c dragonFftFrame is delivered by \l DragonSpectrumAnalyzer::frameReady at the
 * configured frame rate while visualization is active. Each frame is an immutable,
 * implicitly shared snapshot that can be stored in a QML property and bound to
 * visualization UI.
 *
 * Depending on \l channelMode:
 * \list
 * \li In \c DragonSpectrumAnalyzer.Mono mode, \l channels holds 1 element.
 * \li In \c DragonSpectrumAnalyzer.Stereo mode, \l channels holds 2 elements (left, right).
 * \endlist
 *
 * \sa dragonFftChannel, DragonSpectrumAnalyzer
 */
class DRAGONMEDIABACKEND_EXPORT DragonFftFrame
{
    Q_GADGET
    QML_VALUE_TYPE(dragonFftFrame)

    /*!
     * \qmlproperty list<dragonFftChannel> org.kde.dragonmediabackend::dragonFftFrame::channels
     *
     * The channels in this frame: 0 elements for a null frame, 1 element for
     * \c Mono, or 2 elements (left, right) for \c Stereo.
     */
    Q_PROPERTY(QList<DragonFftChannel> channels READ channelsList CONSTANT FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::dragonFftFrame::channelMode
     *
     * The channel mode this frame was computed in (\c DragonSpectrumAnalyzer.Mono
     * or \c DragonSpectrumAnalyzer.Stereo).
     */

    /*!
     * \property DragonFftFrame::channelMode
     *
     * The channel mode this frame was computed in.
     */
    Q_PROPERTY(DragonSpectrumAnalyzer::ChannelMode channelMode READ channelMode CONSTANT FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::dragonFftFrame::timestamp
     *
     * The position in the audio stream this frame was computed from, with
     * millisecond precision. Like all chrono-based duration properties it
     * exposes \c milliseconds, \c seconds, \c valid and \c formatted().
     */

    /*!
     * \property DragonFftFrame::timestamp
     *
     * The position in the audio stream this frame was computed from,
     * truncated to millisecond precision.
     */
    Q_PROPERTY(std::chrono::milliseconds timestamp READ timestampMs CONSTANT FINAL)

public:
    /*!
     * The number of mel scale frequency magnitudes per channel.
     */
    static constexpr std::size_t NUM_FREQUENCIES = DragonFftChannel::NUM_FREQUENCIES;

    /*!
     * The number of smoothed bar magnitudes per channel.
     */
    static constexpr std::size_t NUM_BARS = DragonFftChannel::NUM_BARS;

    /*!
     * Constructs a null frame. channels() returns an empty span and
     * timestamp() returns a default value.
     */
    DragonFftFrame();

    /*!
     * Constructs a mono frame from \a mono and the audio position \a timestamp.
     */
    DragonFftFrame(DragonFftChannel mono, std::chrono::microseconds timestamp);

    /*!
     * Constructs a stereo frame from \a left, \a right, and the audio position \a timestamp.
     */
    DragonFftFrame(DragonFftChannel left, DragonFftChannel right, std::chrono::microseconds timestamp);

    /*!
     * Copies \a other. The underlying data is implicitly shared.
     */
    DragonFftFrame(const DragonFftFrame &other);

    /*!
     * Assigns \a other to this frame. The underlying data is implicitly
     * shared.
     */
    DragonFftFrame &operator=(const DragonFftFrame &other);

    /*!
     * Moves \a other into this frame, leaving \a other null.
     */
    DragonFftFrame(DragonFftFrame &&other) noexcept;

    /*!
     * Move-assigns \a other into this frame, leaving \a other null.
     */
    DragonFftFrame &operator=(DragonFftFrame &&other) noexcept;

    ~DragonFftFrame();

    /*!
     * Returns the channels in this frame: 0 elements for a null frame,
     * 1 element for Mono, or 2 elements (left, right) for Stereo.
     */
    [[nodiscard]] std::span<const DragonFftChannel> channels() const;

    /*!
     * Returns the channel mode this frame was computed in.
     */
    [[nodiscard]] DragonSpectrumAnalyzer::ChannelMode channelMode() const;

    /*!
     * Returns the position in the audio stream the frame was computed
     * from.
     */
    [[nodiscard]] std::chrono::microseconds timestamp() const;

    /*!
     * Returns \c true if \a other describes the same channels and
     * timestamp as this frame.
     */
    [[nodiscard]] bool operator==(const DragonFftFrame &other) const;

    /*!
     * Returns \c true if \a other describes a different frame.
     */
    [[nodiscard]] bool operator!=(const DragonFftFrame &other) const;

private:
    [[nodiscard]] QList<DragonFftChannel> channelsList() const;
    [[nodiscard]] std::chrono::milliseconds timestampMs() const;

    QSharedDataPointer<DragonFftFramePrivate> d;
};

Q_DECLARE_METATYPE(DragonFftFrame)
