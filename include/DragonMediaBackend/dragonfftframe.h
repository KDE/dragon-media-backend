/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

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
 * visualization pipeline for a single point in time: 512
 * \l {https://en.wikipedia.org/wiki/Mel_scale}{mel scale} frequency magnitudes in dB, 24
 * smoothed bar magnitudes derived from them, and the timestamp of the audio they were computed
 * from.
 *
 * Instances are emitted by \l DragonSpectrumAnalyzer through its
 * frameReady() signal at roughly 60fps while visualization is active.
 *
 * The frame is implicitly shared, so copying one is cheap.
 *
 * \sa DragonSpectrumAnalyzer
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
 * Which arrays carry live data depends on \l DragonSpectrumAnalyzer::mode:
 * \list
 * \li In \c BarsOnly mode, \l bars holds the 24 smoothed bar magnitudes and
 *     \l frequencies is zero-filled.
 * \li In \c DetailedOnly mode, \l frequencies holds the 512 \l {https://en.wikipedia.org/wiki/Mel_scale}{mel scale}
 *      magnitudes in dB and \l bars is zero-filled.
 * \li In \c Both mode, both arrays are populated.
 * \endlist
 *
 * \sa DragonSpectrumAnalyzer
 */
class DRAGONMEDIABACKEND_EXPORT DragonFftFrame
{
    Q_GADGET
    QML_VALUE_TYPE(dragonFftFrame)

    /*!
     * \qmlproperty list<real> org.kde.dragonmediabackend::dragonFftFrame::bars
     *
     * The 24 smoothed bar magnitudes for this frame. Zero-filled when
     * \l DragonSpectrumAnalyzer::mode is \c DetailedOnly or for a default frame.
     */

    /*!
     * \property DragonFftFrame::bars
     *
     * The 24 smoothed bar magnitudes for this frame. Zero-filled when
     * \l DragonSpectrumAnalyzer::mode is \c DetailedOnly or for a default frame.
     */
    Q_PROPERTY(QList<float> bars READ barsList CONSTANT FINAL)

    /*!
     * \qmlproperty list<real> org.kde.dragonmediabackend::dragonFftFrame::frequencies
     *
     * The 512 mel scale frequency magnitudes in dB for this frame. Zero-filled
     * when \l DragonSpectrumAnalyzer::mode is \c BarsOnly or for a default frame.
     */

    /*!
     * \property DragonFftFrame::frequencies
     *
     * The 512 mel scale frequency magnitudes in dB for this frame. Zero-filled
     * when \l DragonSpectrumAnalyzer::mode is \c BarsOnly or for a default frame.
     */
    Q_PROPERTY(QList<float> frequencies READ frequenciesList CONSTANT FINAL)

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
     * The number of mel scale frequency magnitudes in frequencies().
     */
    static constexpr std::size_t NUM_FREQUENCIES = 512;

    /*!
     * The number of smoothed bar magnitudes in bars().
     */
    static constexpr std::size_t NUM_BARS = 24;

    /*!
     * Constructs a null frame. frequencies(), bars() and timestamp()
     * return empty and default values respectively.
     */
    DragonFftFrame();

    /*!
     * Constructs a frame from \a frequenciesDb (magnitude in dB per
     * mel scale bin), \a barData (smoothed bar magnitudes) and the
     * audio position \a timestamp the data was computed from.
     */
    DragonFftFrame(std::span<const float> frequenciesDb, std::span<const float> barData, std::chrono::microseconds timestamp);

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
     * Returns the NUM_FREQUENCIES mel scale frequency magnitudes in dB.
     *
     * The returned span is empty for a null frame.
     */
    [[nodiscard]] std::span<const float> frequencies() const;

    /*!
     * Returns the NUM_BARS smoothed bar magnitudes.
     *
     * The returned span is empty for a null frame.
     */
    [[nodiscard]] std::span<const float> bars() const;

    /*!
     * Returns the position in the audio stream the frame was computed
     * from.
     */
    [[nodiscard]] std::chrono::microseconds timestamp() const;

    /*!
     * Returns \c true if \a other describes the same magnitudes and
     * timestamp as this frame.
     */
    [[nodiscard]] bool operator==(const DragonFftFrame &other) const;

    /*!
     * Returns \c true if \a other describes a different frame.
     */
    [[nodiscard]] bool operator!=(const DragonFftFrame &other) const;

private:
    [[nodiscard]] QList<float> barsList() const;
    [[nodiscard]] QList<float> frequenciesList() const;
    [[nodiscard]] std::chrono::milliseconds timestampMs() const;

    QSharedDataPointer<DragonFftFramePrivate> d;
};

Q_DECLARE_METATYPE(DragonFftFrame)
