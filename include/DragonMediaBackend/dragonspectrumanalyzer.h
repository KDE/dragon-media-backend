/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"
#include "dragonplayer.h"

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <cstddef>
#include <memory>

class DragonFftFrame;
class DragonSpectrumAnalyzerPrivate;

/*!
 * \class DragonSpectrumAnalyzer
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonSpectrumAnalyzer
 *
 * \brief Control surface for the FFT visualization stream.
 *
 * DragonSpectrumAnalyzer gives applications access to the spectrum data
 * computed by the visualization stage of a \l DragonPlayer pipeline.
 * While active, it emits frameReady() with \l DragonFftFrame values at
 * the configured frame rate, typically 60fps, which can drive bar and
 * spectrogram visualizers.
 *
 * The analyzer is inactive unless mode() selects a visualization mode,
 * so applications that do not visualize audio pay no FFT cost.
 *
 * \sa DragonPlayer, DragonFftFrame
 */

/*!
 * \qmltype DragonSpectrumAnalyzer
 * \nativetype DragonSpectrumAnalyzer
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Control surface for the FFT visualization stream of a DragonPlayer.
 *
 * DragonSpectrumAnalyzer attaches to a \l DragonPlayer via its required
 * \l player property and emits \l frameReady with \l dragonFftFrame snapshots
 * at the configured \l frameRate while \l mode is not \c Off and the player
 * is playing.
 *
 * \qml
 * DragonPlayer {
 *     id: mediaPlayer
 * }
 *
 * DragonSpectrumAnalyzer {
 *     id: analyzer
 *     player: mediaPlayer
 *     mode: DragonSpectrumAnalyzer.BarsOnly
 *     onFrameReady: (frame) => {
 *         // Use frame.bars or frame.frequencies
 *     }
 * }
 * \endqml
 *
 * \sa DragonPlayer, dragonFftFrame
 */

class DRAGONMEDIABACKEND_EXPORT DragonSpectrumAnalyzer : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(DragonSpectrumAnalyzer)

    /*!
     * \qmlproperty DragonPlayer org.kde.dragonmediabackend::DragonSpectrumAnalyzer::player
     *
     * The \l DragonPlayer whose audio pipeline is analyzed. This property is
     * required when instantiating DragonSpectrumAnalyzer in QML.
     */

    /*!
     * \property DragonSpectrumAnalyzer::player
     *
     * The \l DragonPlayer whose audio pipeline is analyzed.
     */
    Q_PROPERTY(DragonPlayer *player READ player WRITE setPlayer NOTIFY playerChanged REQUIRED FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonSpectrumAnalyzer::mode
     *
     * Which parts of the frame data are computed and delivered:
     * \c DragonSpectrumAnalyzer.Off, \c DragonSpectrumAnalyzer.BarsOnly,
     * \c DragonSpectrumAnalyzer.DetailedOnly, or \c DragonSpectrumAnalyzer.Both.
     * Setting the mode to \c Off deactivates the analyzer.
     */

    /*!
     * \property DragonSpectrumAnalyzer::mode
     *
     * Which parts of the frame data are computed and delivered. Setting
     * the mode to Off deactivates the analyzer.
     */
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonSpectrumAnalyzer::channelMode
     *
     * How audio channels are analyzed:
     * \c DragonSpectrumAnalyzer.Mono (downmixed to a single spectrum, the default)
     * or \c DragonSpectrumAnalyzer.Stereo (separate left and right spectra).
     */

    /*!
     * \property DragonSpectrumAnalyzer::channelMode
     *
     * How audio channels are analyzed (Mono or Stereo). Defaults to Mono.
     */
    Q_PROPERTY(ChannelMode channelMode READ channelMode WRITE setChannelMode NOTIFY channelModeChanged FINAL)

    /*!
     * \qmlproperty int org.kde.dragonmediabackend::DragonSpectrumAnalyzer::frameRate
     *
     * The target number of frames delivered per second. Clamped to the
     * range supported by the pipeline.
     */

    /*!
     * \property DragonSpectrumAnalyzer::frameRate
     *
     * The target number of frames delivered per second. Clamped to the
     * range supported by the pipeline.
     */
    Q_PROPERTY(int frameRate READ frameRate WRITE setFrameRate NOTIFY frameRateChanged FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::DragonSpectrumAnalyzer::active
     *
     * Whether frames are currently being emitted. This is \c true when
     * \l mode is not \c Off, \l player is set, and the player is playing.
     */

    /*!
     * \property DragonSpectrumAnalyzer::active
     *
     * Whether frames are currently being emitted. This is \c true when
     * the mode is not Off and the player pipeline is running.
     */
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged FINAL)

public:
    /*!
     * \enum DragonSpectrumAnalyzer::Mode
     *
     * The visualization data to deliver.
     *
     * \value Off
     *        No visualization data is computed.
     * \value BarsOnly
     *        Only the smoothed bar magnitudes are delivered.
     * \value DetailedOnly
     *        Only the detailed frequency magnitudes are delivered.
     * \value Both
     *        Both bars and detailed magnitudes are delivered.
     */
    enum class Mode {
        Off,
        BarsOnly,
        DetailedOnly,
        Both
    };
    Q_ENUM(Mode)

    /*!
     * \enum DragonSpectrumAnalyzer::ChannelMode
     *
     * How audio channels are analyzed.
     *
     * \value Mono
     *        Channels are downmixed to mono and a single spectrum is computed.
     * \value Stereo
     *        Separate left and right spectra are computed (mono inputs are
     *        mirrored to both channels).
     */
    enum class ChannelMode {
        Mono,
        Stereo
    };
    Q_ENUM(ChannelMode)

    /*!
     * Constructs an analyzer with \a parent as its QObject parent, without
     * an attached player. Intended for QML instantiation (where \l player is
     * required); C++ callers should use
     * \c DragonSpectrumAnalyzer(DragonPlayer *player, QObject *parent).
     */
    explicit DragonSpectrumAnalyzer(QObject *parent = nullptr);

    /*!
     * Constructs an analyzer for the pipeline of \a player, with \a parent
     * as its QObject parent. The analyzer starts in the Off mode.
     */
    explicit DragonSpectrumAnalyzer(DragonPlayer *player, QObject *parent = nullptr);
    ~DragonSpectrumAnalyzer() override;

    DragonSpectrumAnalyzer(const DragonSpectrumAnalyzer &) = delete;
    DragonSpectrumAnalyzer &operator=(const DragonSpectrumAnalyzer &) = delete;
    DragonSpectrumAnalyzer(DragonSpectrumAnalyzer &&) = delete;
    DragonSpectrumAnalyzer &operator=(DragonSpectrumAnalyzer &&) = delete;

    /*!
     * Returns the player this analyzer is attached to, or \c nullptr if
     * detached or if the player has been destroyed.
     */
    [[nodiscard]] DragonPlayer *player() const;

    /*!
     * Returns the visualization mode.
     */
    [[nodiscard]] Mode mode() const;

    /*!
     * Returns the channel mode (Mono or Stereo).
     */
    [[nodiscard]] ChannelMode channelMode() const;

    /*!
     * Returns the target frame rate in frames per second.
     */
    [[nodiscard]] int frameRate() const;

    /*!
     * Returns \c true if frames are currently being emitted.
     */
    [[nodiscard]] bool isActive() const;

public Q_SLOTS:
    /*!
     * Sets the visualization mode to \a mode. Setting Off stops frame
     * emission, any other value starts it.
     */
    void setMode(DragonSpectrumAnalyzer::Mode mode);

    /*!
     * Sets the channel mode to \a channelMode.
     */
    void setChannelMode(DragonSpectrumAnalyzer::ChannelMode channelMode);

    /*!
     * Sets the target frame rate to \a framesPerSecond.
     */
    void setFrameRate(int framesPerSecond);

Q_SIGNALS:
    /*!
     * Emitted when the attached player changes to \a player.
     */
    void playerChanged(DragonPlayer *player);

    /*!
     * Emitted when the visualization mode changes to \a mode.
     */
    void modeChanged(DragonSpectrumAnalyzer::Mode mode);

    /*!
     * Emitted when the channel mode changes to \a channelMode.
     */
    void channelModeChanged(DragonSpectrumAnalyzer::ChannelMode channelMode);

    /*!
     * Emitted when the target frame rate changes to \a rate.
     */
    void frameRateChanged(int rate);

    /*!
     * Emitted when frame emission starts or stops, with the new state in
     * \a active.
     */
    void activeChanged(bool active);

    /*!
     * \qmlsignal void org.kde.dragonmediabackend::DragonSpectrumAnalyzer::frameReady(dragonFftFrame frame)
     *
     * Emitted while the analyzer is active, delivering one \a frame of
     * spectrum data as a \l dragonFftFrame value at the configured frame rate.
     */

    /*!
     * Emitted while the analyzer is active, delivering one \a frame of
     * spectrum data at the configured frame rate.
     *
     * In QML, \a frame is delivered as a readable \l dragonFftFrame value
     * exposing \c channels, \c channelMode, and \c timestamp.
     */
    void frameReady(const DragonFftFrame &frame);

protected:
    // Accessible to moc/QML via Q_PROPERTY(WRITE setPlayer) and qmltc-generated
    // subclasses, not normal C++ callers.
    void setPlayer(DragonPlayer *player);

private:
    friend class Diagnostics;
    friend class DragonSpectrumAnalyzerPrivate;

    [[nodiscard]] std::size_t fftPipeReady() const;

    std::unique_ptr<DragonSpectrumAnalyzerPrivate> d;
};

#include "dragonfftframe.h"
