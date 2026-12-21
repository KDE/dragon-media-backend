/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

#include "dragonaudiooutput.h"
#include "dragonicymetadata.h"
#include "dragonreplaygain.h"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <memory>
#include <optional>

#include "dragonsourceoptions.h"

class DragonAudioOutput;
class DragonPlayerPrivate;
class DragonReplayGain;

/*!
 * \class DragonPlayer
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonPlayer
 *
 * \brief Audio playback controller.
 *
 * DragonPlayer is the main entry point of Dragon Media Backend. It manages
 * the state machine for media selection and playback of audio files.
 *
 * It can support gapless playback between sequential tracks: when aboutToFinish() is
 * emitted the application can set nextSource() and it will play that track immediately
 * after the current track is finished..
 *
 * \sa DragonAudioOutput, DragonSpectrumAnalyzer, DragonIcyMetadata
 */

/*!
 * \qmltype DragonPlayer
 * \nativetype DragonPlayer
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief Audio playback controller for QML.
 *
 * DragonPlayer plays audio from local files and network streams, and
 * supports gapless transitions between sequential tracks: when
 * \l aboutToFinish is emitted, set \l nextSource to play the next
 * track immediately after the current one.
 *
 * \qml
 * DragonPlayer {
 *     id: player
 *     source: "file:///home/user/music/song.flac"
 *     prefinishMark.milliseconds: 2000
 *     onAboutToFinish: player.nextSource = playlist.next()
 * }
 * \endqml
 *
 * \sa DragonAudioOutput
 */

class DRAGONMEDIABACKEND_EXPORT DragonPlayer : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(DragonPlayer)

public:
    /*!
     * \enum DragonPlayer::PlaybackState
     *
     * The playback state of the player.
     *
     * \value StoppedState
     *        No media is being played.
     * \value PlayingState
     *        Media is being played.
     * \value PausedState
     *        Playback is paused and can be resumed with play().
     */
    enum class PlaybackState {
        StoppedState,
        PlayingState,
        PausedState
    };
    Q_ENUM(PlaybackState)

    /*!
     * \enum DragonPlayer::MediaStatus
     *
     * The status of the loaded media.
     *
     * \value NoMedia
     *        No source has been set.
     * \value LoadingMedia
     *        The source is being opened and probed.
     * \value LoadedMedia
     *        The source is loaded and possibly playing.
     * \value BufferingMedia
     *        Buffering the network stream.
     * \value StalledMedia
     *        The network stream has stalled.
     * \value BufferedMedia
     *        Enough of a network stream is buffered for playback.
     * \value EndOfMedia
     *        Playback reached the end of the source.
     * \value InvalidMedia
     *        Something if off; check the DragonPlayer::error.
     */
    enum class MediaStatus {
        NoMedia,
        LoadingMedia,
        LoadedMedia,
        BufferingMedia,
        StalledMedia,
        BufferedMedia,
        EndOfMedia,
        InvalidMedia
    };
    Q_ENUM(MediaStatus)

    /*!
     * \enum DragonPlayer::Error
     *
     * The error state of the player.
     *
     * \value NoError
     *        No error occurred.
     * \value ResourceError
     *        An audio resource could not be acquired.
     * \value FormatError
     *        The media format is not supported.
     * \value NetworkError
     *        A network error occurred while streaming.
     * \value AccessDenied
     *        Access to the source is denied.
     */
    enum class Error {
        NoError,
        ResourceError,
        FormatError,
        NetworkError,
        AccessDenied
    };
    Q_ENUM(Error)

    /*!
     *
     * Constructs the main controller. The audio output backends  - PipeWire, PulseAudio, SDL3
     * - are probed in that order until a functional backend is found. Note that SDL Audio
     * itself has a similar driver abstraction layer with multiple backends and is likely
     * used anywhere outside of the Linux/Unix desktop environment.
     */
    explicit DragonPlayer(QObject *parent = nullptr);

    /*!
     * Constructs a player using the audio backend \a requestedBackend,
     * falling back to probing when it is not available.
     */
    explicit DragonPlayer(DragonAudioOutput::Backend requestedBackend, QObject *parent = nullptr);
    ~DragonPlayer() override;

    DragonPlayer(const DragonPlayer &) = delete;
    DragonPlayer &operator=(const DragonPlayer &) = delete;
    DragonPlayer(DragonPlayer &&) = delete;
    DragonPlayer &operator=(DragonPlayer &&) = delete;

    /*!
     * \qmlproperty url org.kde.dragonmediabackend::DragonPlayer::source
     *
     * The media being played. Setting a new source while playing stops
     * playback, resets the position, and starts loading the new media.
     */

    /*!
     * \property DragonPlayer::source
     *
     * The media being played. If it's currently playing, setting a new source
     * stops playback, resets the position, and starts loading the new media.
     *
     * Local files, http(s) radio streams, KIO URLs, and audio CD tracks are
     * supported. CD tracks use the same \c audiocd:/ URLs that Dolphin and
     * the audiocd KIO worker produce, for example
     * \c {audiocd:/Track 03.wav?device=/dev/sr0}; \l DragonCdTrack::url()
     * builds them, and \l DragonCdTocReader reads the disc's track list
     * before playback starts.
     */
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged FINAL)

    /*!
     * \qmlproperty url org.kde.dragonmediabackend::DragonPlayer::nextSource
     *
     * The source played when the current track finishes, used for gapless
     * transitions. Set it in response to \l aboutToFinish.
     */

    /*!
     * \property DragonPlayer::nextSource
     *
     * The source played when the current track finishes, used for
     * gapless transitions. Set it in response to aboutToFinish().
     *
     * Gapless transitions are supported for local files and \c audiocd:/ CD
     * track URLs (when the backend is built with libcdio); other sources
     * advance without the gapless handoff.
     *
     * \sa aboutToFinish()
     */
    Q_PROPERTY(QUrl nextSource READ nextSource WRITE setNextSource NOTIFY nextSourceChanged FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonPlayer::playbackState
     *
     * The current playback state: DragonPlayer.StoppedState,
     * DragonPlayer.PlayingState, or DragonPlayer.PausedState.
     */

    /*!
     * \property DragonPlayer::playbackState
     *
     * The current playback state.
     */
    Q_PROPERTY(PlaybackState playbackState READ playbackState NOTIFY playbackStateChanged FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonPlayer::status
     *
     * The status of the loaded media: DragonPlayer.NoMedia,
     * DragonPlayer.LoadingMedia, DragonPlayer.LoadedMedia,
     * DragonPlayer.BufferingMedia, DragonPlayer.StalledMedia,
     * DragonPlayer.BufferedMedia, DragonPlayer.EndOfMedia, or
     * DragonPlayer.InvalidMedia.
     */

    /*!
     * \property DragonPlayer::status
     *
     * The status of the loaded media.
     */
    Q_PROPERTY(MediaStatus status READ status NOTIFY statusChanged FINAL)

    /*!
     * \qmlproperty enumeration org.kde.dragonmediabackend::DragonPlayer::error
     *
     * The error state of the player, DragonPlayer.NoError when there is
     * no error.
     */

    /*!
     * \property DragonPlayer::error
     *
     * The error state of the player, NoError when there is no error.
     */
    Q_PROPERTY(Error error READ error NOTIFY errorChanged FINAL)

    /*!
     * \qmlproperty string org.kde.dragonmediabackend::DragonPlayer::errorString
     *
     * A human-readable description of the current error, if any.
     */

    /*!
     * \property DragonPlayer::errorString
     *
     * A human-readable description of the current error, if any.
     */
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::DragonPlayer::duration
     *
     * The duration of the current source, invalid for streams of unknown
     * duration.
     */

    /*!
     * \property DragonPlayer::duration
     *
     * The duration of the current source, an empty std::optional for
     * streams of unknown duration.
     */
    Q_PROPERTY(std::optional<std::chrono::milliseconds> duration READ duration NOTIFY durationChanged FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::DragonPlayer::position
     *
     * The playback position. Assigning to it seeks playback.
     */

    /*!
     * \property DragonPlayer::position
     *
     * The playback position. Setting it while a source is loaded seeks
     * playback.
     */
    Q_PROPERTY(std::chrono::milliseconds position READ position WRITE setPosition NOTIFY positionChanged FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::DragonPlayer::seekable
     *
     * Whether the playback position of the current source can be changed.
     * Radio streams are typically not seekable.
     */

    /*!
     * \property DragonPlayer::seekable
     *
     * Whether the playback position of the current source can be
     * changed. Radio streams are typically not seekable.
     */
    Q_PROPERTY(bool seekable READ isSeekable NOTIFY seekableChanged FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::DragonPlayer::bufferProgress
     *
     * How much of a network stream has been buffered, from 0.0 to 1.0.
     * Always 1.0 for fully buffered local files.
     */

    /*!
     * \property DragonPlayer::bufferProgress
     *
     * How much of a network stream has been buffered, from 0.0 to 1.0.
     * Always 1.0 for fully buffered local files.
     */
    Q_PROPERTY(qreal bufferProgress READ bufferProgress NOTIFY bufferProgressChanged FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::DragonPlayer::prefinishMark
     *
     * How long before the end of the source \l aboutToFinish is emitted.
     * The default is 2 seconds.
     */

    /*!
     * \property DragonPlayer::prefinishMark
     *
     * How long before the end of the source aboutToFinish() is emitted,
     * allowing the next source to be queued for a gapless transition.
     * The default is 2 seconds.
     *
     * \sa aboutToFinish()
     */
    Q_PROPERTY(std::chrono::milliseconds prefinishMark READ prefinishMark WRITE setPrefinishMark NOTIFY prefinishMarkChanged FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::DragonPlayer::pauseFadeDuration
     *
     * The duration over which audio fades to silence when \l pause() is called.
     * The default is 0 milliseconds (immediate pause). Clamped to
     * \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION]. Calling \l play()
     * during an in-flight pause fade cancels the fade and resumes immediately
     * at full gain.
     */

    /*!
     * \property DragonPlayer::pauseFadeDuration
     *
     * The duration over which audio fades to silence when pause() is called.
     * The default is 0 milliseconds (immediate pause). Clamped to
     * \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION]. Calling play()
     * during an in-flight pause fade cancels the fade and resumes immediately
     * at full gain.
     *
     * \sa pause(), stopFadeDuration
     */
    Q_PROPERTY(std::chrono::milliseconds pauseFadeDuration READ pauseFadeDuration WRITE setPauseFadeDuration NOTIFY pauseFadeDurationChanged FINAL)

    /*!
     * \qmlproperty dragonDuration org.kde.dragonmediabackend::DragonPlayer::stopFadeDuration
     *
     * The duration over which audio fades to silence when \l stop() is called
     * while playing. The default is 0 milliseconds (immediate stop). Clamped
     * to \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION].
     */

    /*!
     * \property DragonPlayer::stopFadeDuration
     *
     * The duration over which audio fades to silence when stop() is called
     * while playing. The default is 0 milliseconds (immediate stop). Clamped
     * to \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION].
     *
     * \sa stop(), pauseFadeDuration
     */
    Q_PROPERTY(std::chrono::milliseconds stopFadeDuration READ stopFadeDuration WRITE setStopFadeDuration NOTIFY stopFadeDurationChanged FINAL)

    /*!
     * \qmlproperty DragonAudioOutput org.kde.dragonmediabackend::DragonPlayer::audioOutput
     *
     * The \l DragonAudioOutput controlling volume and mute for this
     * player. Created and owned by the player.
     */

    /*!
     * \property DragonPlayer::audioOutput
     *
     * The \l DragonAudioOutput instance controlling volume and mute for
     * this player. The instance is owned by the player and constant for
     * its lifetime.
     */
    Q_PROPERTY(DragonAudioOutput *audioOutput READ audioOutput CONSTANT FINAL)

    /*!
     * \qmlproperty DragonReplayGain org.kde.dragonmediabackend::DragonPlayer::replayGain
     *
     * The \l DragonReplayGain controlling ReplayGain 2.0 loudness normalization
     * for this player. Created and owned by the player.
     */

    /*!
     * \property DragonPlayer::replayGain
     *
     * The \l DragonReplayGain instance controlling ReplayGain 2.0 loudness
     * normalization for this player. The instance is owned by the player and
     * constant for its lifetime.
     */
    Q_PROPERTY(DragonReplayGain *replayGain READ replayGain CONSTANT FINAL)

    /*!
     * \qmlproperty string org.kde.dragonmediabackend::DragonPlayer::streamName
     *
     * The display name of the audio stream as shown by the audio server
     * (for example PipeWire's \c media.name or PulseAudio's \c media.name).
     */

    /*!
     * \property DragonPlayer::streamName
     *
     * The display name of the audio stream as shown by the audio server
     * (for example PipeWire's \c media.name or PulseAudio's \c media.name).
     */
    Q_PROPERTY(QString streamName READ streamName WRITE setStreamName NOTIFY streamNameChanged FINAL)

    /*!
     * Returns the \l DragonAudioOutput instance controlling volume and
     * mute for this player. The instance is owned by the player.
     */
    [[nodiscard]] DragonAudioOutput *audioOutput() const;

    /*!
     * Returns the \l DragonReplayGain instance controlling ReplayGain 2.0
     * loudness normalization for this player. The instance is owned by the player.
     */
    [[nodiscard]] DragonReplayGain *replayGain() const;

    /*!
     * Returns the display name of the audio stream as shown by the audio
     * server, or an empty string if no custom name has been set.
     */
    [[nodiscard]] QString streamName() const;

    /*!
     * Returns the media being played.
     */
    [[nodiscard]] QUrl source() const;

    /*!
     * Returns the playback options that were passed to setSource(const QUrl &, const DragonSourceOptions &)
     * for the current source, or default-constructed options if none were specified.
     */
    [[nodiscard]] DragonSourceOptions sourceOptions() const;

    /*!
     * Returns the source queued for the gapless transition at the end
     * of the current track, or an empty URL if none is set.
     */
    [[nodiscard]] QUrl nextSource() const;

    /*!
     * Returns the playback options queued for nextSource() via
     * setNextSource(const QUrl &, const DragonSourceOptions &), or
     * default-constructed options if none were specified.
     */
    [[nodiscard]] DragonSourceOptions nextSourceOptions() const;

    /*!
     * Returns the current playback state.
     */
    [[nodiscard]] PlaybackState playbackState() const;

    /*!
     * Returns the status of the loaded media.
     */
    [[nodiscard]] MediaStatus status() const;

    /*!
     * Returns the error state of the player.
     */
    [[nodiscard]] Error error() const; // NOLINT(clazy-qproperty-type-mismatch) error and errorString intentionally share the errorChanged signal

    /*!
     * Returns a human-readable description of the current error, if any.
     */
    [[nodiscard]] QString errorString() const;

    /*!
     * Returns the duration of the current source, or an empty
     * std::optional for streams of unknown duration.
     */
    // NOLINTNEXTLINE(clazy-qproperty-type-mismatch) clazy desugars std::chrono::milliseconds inside std::optional
    [[nodiscard]] std::optional<std::chrono::milliseconds> duration() const;

    /*!
     * Returns the playback position.
     */
    [[nodiscard]] std::chrono::milliseconds position() const;

    /*!
     * Returns whether the current source is seekable.
     */
    [[nodiscard]] bool isSeekable() const;

    /*!
     * Returns whether the current source is seekable.
     * \deprecated Use isSeekable() instead.
     */
    [[deprecated("Use isSeekable() instead")]] [[nodiscard]] bool seekable() const;

    /*!
     * Returns how much of a network stream has been buffered, from 0.0
     * to 1.0.
     */
    [[nodiscard]] qreal bufferProgress() const;

    /*!
     * Returns how long before the end of the source aboutToFinish() is
     * emitted.
     */
    [[nodiscard]] std::chrono::milliseconds prefinishMark() const;

    /*!
     * Returns the fade-out duration used when pause() is called.
     */
    [[nodiscard]] std::chrono::milliseconds pauseFadeDuration() const;

    /*!
     * Returns the fade-out duration used when stop() is called while playing.
     */
    [[nodiscard]] std::chrono::milliseconds stopFadeDuration() const;

Q_SIGNALS:
    /*!
     * Emitted when the source property changes.
     */
    void sourceChanged();

    /*!
     * Emitted when the queued next source changes.
     */
    void nextSourceChanged();

    /*!
     * \qmlsignal void org.kde.dragonmediabackend::DragonPlayer::trackChanged()
     *
     * Emitted when the playing track changes, for example on a gapless
     * transition or a source change.
     *
     * The corresponding handler is \c onTrackChanged.
     */

    /*!
     * Emitted when the playing track changes, for example on a gapless
     * transition or a source change.
     */
    void trackChanged();

    /*!
     * \qmlsignal void org.kde.dragonmediabackend::DragonPlayer::playbackStateChanged(enumeration newState, enumeration oldState)
     *
     * Emitted when the playback state changes to \a newState, with the
     * previous state in \a oldState.
     *
     * The corresponding handler is \c onPlaybackStateChanged.
     */

    /*!
     * Emitted when the playback state changes to \a newState, with the
     * previous state in \a oldState.
     */
    void playbackStateChanged(DragonPlayer::PlaybackState newState, DragonPlayer::PlaybackState oldState);

    /*!
     * Emitted when the playback state changes to \a newState, with the
     * previous state in \a oldState.
     * \deprecated Use playbackStateChanged instead.
     */
    [[deprecated("Use playbackStateChanged instead")]] void stateChanged(DragonPlayer::PlaybackState newState, DragonPlayer::PlaybackState oldState);

    /*!
     * Emitted when the media status changes to \a status.
     */
    void statusChanged(DragonPlayer::MediaStatus status);

    /*!
     * Emitted when the error state changes to \a error.
     */
    void errorChanged(DragonPlayer::Error error); // NOLINT(clazy-qproperty-type-mismatch) error and errorString intentionally share this signal

    /*!
     * Emitted when the duration of the current source changes to \a
     * duration. The optional is empty for streams of unknown duration.
     */
    // NOLINTNEXTLINE(clazy-qproperty-type-mismatch) clazy desugars std::chrono::milliseconds inside std::optional
    void durationChanged(std::optional<std::chrono::milliseconds> duration);

    /*!
     * Emitted while playing, when the playback position changes to \a
     * position.
     */
    void positionChanged(std::chrono::milliseconds position);

    /*!
     * Emitted when the seekable state of the current source changes to
     * \a seekable.
     */
    void seekableChanged(bool seekable);

    /*!
     * Emitted when the buffered amount of a network stream changes,
     * with the new fraction in \a progress.
     */
    void bufferProgressChanged(qreal progress);

    /*!
     * Emitted when the prefinish mark changes to \a msec.
     */
    void prefinishMarkChanged(std::chrono::milliseconds msec);

    /*!
     * Emitted when the pause fade-out duration changes to \a msec.
     */
    void pauseFadeDurationChanged(std::chrono::milliseconds msec);

    /*!
     * Emitted when the stop fade-out duration changes to \a msec.
     */
    void stopFadeDurationChanged(std::chrono::milliseconds msec);

    /*!
     * Emitted when the stream name changes to \a name.
     */
    void streamNameChanged(const QString &name);

    /*!
     * \qmlsignal void org.kde.dragonmediabackend::DragonPlayer::aboutToFinish()
     *
     * Emitted prefinishMark milliseconds before the current source
     * finishes. Set nextSource in response to queue the next track for a
     * gapless transition.
     *
     * The corresponding handler is \c onAboutToFinish.
     */

    /*!
     * Emitted prefinishMark() milliseconds before the current source
     * finishes. Set nextSource() in response to queue the next track
     * for a gapless transition.
     *
     * \sa nextSource, setNextSource(), prefinishMark
     */
    void aboutToFinish();

    /*!
     * \qmlsignal void org.kde.dragonmediabackend::DragonPlayer::currentPlayingForRadiosChanged(dragonIcyMetadata metadata)
     *
     * Emitted when the ICY metadata of a radio stream changes, with the
     * new \a metadata. Typically reports the track currently playing.
     *
     * The corresponding handler is \c onCurrentPlayingForRadiosChanged.
     */

    /*!
     * Emitted when the ICY metadata of a radio stream changes, with the
     * new \a metadata. Typically reports the track currently playing.
     */
    void currentPlayingForRadiosChanged(const DragonIcyMetadata &metadata);

public Q_SLOTS:
    /*!
     * Sets the media to be played to \a source. Any current playback is
     * stopped and the position is reset.
     */
    void setSource(const QUrl &source);

    /*!
     * Sets the media to be played to \a source with the crossfade
     * behavior described by \a options: when a source is currently
     * playing, it fades out while \a source fades in over
     * DragonSourceOptions::crossfadeDuration(). The duration defaults to
     * zero, which switches sources immediately like setSource(\a source).
     */
    void setSource(const QUrl &source, const DragonSourceOptions &options);

    /*!
     * Queues \a nextSource to be played when the current source
     * finishes, providing a gapless transition.
     */
    void setNextSource(const QUrl &nextSource);

    /*!
     * Queues \a nextSource to be played when the current source finishes,
     * applying \a options (such as ReplayGain 2.0 normalization) when the
     * gapless transition occurs.
     */
    void setNextSource(const QUrl &nextSource, const DragonSourceOptions &options);

    /*!
     * Sets the display name of the audio stream to \a name, as shown by the
     * audio server (for example PipeWire's \c media.name or PulseAudio's
     * \c media.name property). If \a name is empty, the application display
     * name is used instead. The name is applied live when a stream is open
     * and seeds the stream properties when playback opens one.
     */
    void setStreamName(const QString &name);

    /*!
     * Seeks to \a position into the current source, when it is seekable.
     */
    void setPosition(std::chrono::milliseconds position);

    /*!
     * Sets the prefinish mark to \a msec.
     *
     * \sa aboutToFinish()
     */
    void setPrefinishMark(std::chrono::milliseconds msec);

    /*!
     * Sets the fade-out duration used on pause() to \a msec, clamped to
     * \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION].
     *
     * \sa pauseFadeDuration, pause()
     */
    void setPauseFadeDuration(std::chrono::milliseconds msec);

    /*!
     * Sets the fade-out duration used on stop() while playing to \a msec,
     * clamped to \c [0ms, DragonSourceOptions::MAX_CROSSFADE_DURATION].
     *
     * \sa stopFadeDuration, stop()
     */
    void setStopFadeDuration(std::chrono::milliseconds msec);

    /*!
     * \qmlmethod void org.kde.dragonmediabackend::DragonPlayer::play()
     *
     * Starts or resumes playback of the current source.
     */

    /*!
     * Starts or resumes playback of the current source.
     */
    void play();

    /*!
     * \qmlmethod void org.kde.dragonmediabackend::DragonPlayer::pause()
     *
     * Pauses playback. Call play() to resume from the same position.
     */

    /*!
     * Pauses playback. Call play() to resume from the same position.
     */
    void pause();

    /*!
     * \qmlmethod void org.kde.dragonmediabackend::DragonPlayer::stop()
     *
     * Stops playback and resets the position. The source remains loaded.
     */

    /*!
     * Stops playback and resets the position. The source remains loaded
     * and playback can be restarted with play().
     */
    void stop();

private:
    friend class Diagnostics;
    friend class DragonPlayerPrivate;
    friend class DragonSpectrumAnalyzer;
    friend class DragonSpectrumAnalyzerPrivate;

private:
    std::unique_ptr<DragonPlayerPrivate> d;
};
