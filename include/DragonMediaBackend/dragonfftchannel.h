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

#include <cstddef>
#include <span>

class DragonFftChannelPrivate;

/*!
 * \class DragonFftChannel
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonFftChannel
 *
 * \brief Value object holding FFT magnitudes for a single audio channel.
 *
 * A DragonFftChannel carries 512 \l {https://en.wikipedia.org/wiki/Mel_scale}{mel scale}
 * frequency magnitudes in dB and 24 smoothed bar magnitudes derived from them.
 *
 * Instances are obtained from a \l DragonFftFrame and are implicitly shared.
 *
 * \sa DragonFftFrame, DragonSpectrumAnalyzer
 */

/*!
 * \qmlvaluetype dragonFftChannel
 * \nativetype DragonFftChannel
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Immutable snapshot of one channel's FFT magnitudes.
 *
 * A \c dragonFftChannel exposes \l bars, \l frequencies, and \l empty.
 * When \l empty is \c true (a default-constructed channel), \l bars and
 * \l frequencies are zero-filled.
 *
 * \sa dragonFftFrame, DragonSpectrumAnalyzer
 */
class DRAGONMEDIABACKEND_EXPORT DragonFftChannel
{
    Q_GADGET
    QML_VALUE_TYPE(dragonFftChannel)

    /*!
     * \qmlproperty list<real> org.kde.dragonmediabackend::dragonFftChannel::bars
     *
     * The 24 smoothed bar magnitudes for this channel. Zero-filled when
     * \l DragonSpectrumAnalyzer::mode is \c DetailedOnly or when \l empty is \c true.
     */
    Q_PROPERTY(QList<float> bars READ barsList CONSTANT FINAL)

    /*!
     * \qmlproperty list<real> org.kde.dragonmediabackend::dragonFftChannel::frequencies
     *
     * The 512 mel scale frequency magnitudes in dB for this channel. Zero-filled
     * when \l DragonSpectrumAnalyzer::mode is \c BarsOnly or when \l empty is \c true.
     */
    Q_PROPERTY(QList<float> frequencies READ frequenciesList CONSTANT FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::dragonFftChannel::empty
     *
     * \c true if this channel carries no data (e.g. a default-constructed channel).
     */
    Q_PROPERTY(bool empty READ isEmpty CONSTANT FINAL)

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
     * Constructs an empty channel. isEmpty() returns \c true, and frequencies()
     * and bars() return zero-filled spans.
     */
    DragonFftChannel();

    /*!
     * Constructs a channel from \a frequenciesDb (magnitude in dB per
     * mel scale bin) and \a barData (smoothed bar magnitudes).
     */
    DragonFftChannel(std::span<const float> frequenciesDb, std::span<const float> barData);

    DragonFftChannel(const DragonFftChannel &other);
    DragonFftChannel &operator=(const DragonFftChannel &other);
    DragonFftChannel(DragonFftChannel &&other) noexcept;
    DragonFftChannel &operator=(DragonFftChannel &&other) noexcept;
    ~DragonFftChannel();

    /*!
     * Returns the NUM_FREQUENCIES mel scale frequency magnitudes in dB.
     */
    [[nodiscard]] std::span<const float> frequencies() const;

    /*!
     * Returns the NUM_BARS smoothed bar magnitudes.
     */
    [[nodiscard]] std::span<const float> bars() const;

    /*!
     * Returns \c true if this channel carries no computed spectrum data.
     */
    [[nodiscard]] bool isEmpty() const;

    [[nodiscard]] bool operator==(const DragonFftChannel &other) const;
    [[nodiscard]] bool operator!=(const DragonFftChannel &other) const;

private:
    [[nodiscard]] QList<float> barsList() const;
    [[nodiscard]] QList<float> frequenciesList() const;

    QSharedDataPointer<DragonFftChannelPrivate> d;
};

Q_DECLARE_METATYPE(DragonFftChannel)
