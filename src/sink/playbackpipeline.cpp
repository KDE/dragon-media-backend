/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "playbackpipeline.h"
#include "audiosink.h"
#include "dragonmediabackend_audio_logging.h"
#include "nullaudiosink.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QPointer>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace
{

float sliderToLinearGain(float sliderValue)
{
    sliderValue = std::clamp(sliderValue, 0.0f, 1.0f);

    if (sliderValue <= 0.001f) {
        return 0.0f;
    }

    if (sliderValue >= 0.99f) {
        return 1.0f;
    }

    constexpr float LOG100 = 4.60517018599f;
    return -std::log(1.0f - sliderValue) / LOG100;
}

float linearGainToSlider(float linearGain)
{
    if (linearGain <= 0.0f) {
        return 0.0f;
    }
    if (linearGain >= 1.0f) {
        return 1.0f;
    }
    constexpr float LOG100 = 4.60517018599f;
    return 1.0f - std::exp(-linearGain * LOG100);
}
}

PlaybackPipeline::PlaybackPipeline(std::unique_ptr<AudioSink> sink, QObject *parent)
    : QObject(parent)
    , m_sink(std::move(sink))
{
    if (!m_sink) {
        m_sink = std::make_unique<NullAudioSink>();
    }
    connect(m_sink.get(), &AudioSink::errorOccurred, this, &PlaybackPipeline::errorOccurred);
}

PlaybackPipeline::~PlaybackPipeline()
{
    destroyVoices();
}

std::unique_ptr<Voice> PlaybackPipeline::makeVoice(Pipe<float> *pipe)
{
    const std::uint64_t generation = m_nextVoiceGeneration++;

    const QPointer<PlaybackPipeline> pipeline = this;
    QCoreApplication *const context = QCoreApplication::instance();

    Voice::Notifiers notifiers;
    notifiers.trackStarted =
        [pipeline, context](std::uint64_t generation, std::uint32_t trackId, std::optional<std::chrono::milliseconds> duration, std::uint64_t streamEpoch) {
            if (!context) {
                return;
            }
            QMetaObject::invokeMethod(
                context,
                [pipeline, generation, trackId, duration, streamEpoch]() {
                    if (!pipeline) {
                        return;
                    }
                    if (generation == pipeline->m_primaryGeneration && pipeline->m_primary && pipeline->m_primary->clock().streamEpoch() == streamEpoch
                        && !pipeline->m_primary->clock().isSwitchArmed()) {
                        Q_EMIT pipeline->trackStarted(trackId, duration);
                    }
                },
                Qt::QueuedConnection);
        };
    notifiers.formatChangeRequired = [pipeline, context](std::uint64_t generation, int sampleRate, int channels, std::uint64_t streamEpoch) {
        if (!context) {
            return;
        }
        QMetaObject::invokeMethod(
            context,
            [pipeline, generation, sampleRate, channels, streamEpoch]() {
                if (!pipeline) {
                    return;
                }
                if (generation == pipeline->m_primaryGeneration && pipeline->m_primary && pipeline->m_primary->clock().streamEpoch() == streamEpoch
                    && !pipeline->m_primary->clock().isSwitchArmed()) {
                    Q_EMIT pipeline->formatChangeRequired(sampleRate, channels);
                }
            },
            Qt::QueuedConnection);
    };
    notifiers.fadingFinished = [pipeline, context, pipe](std::uint64_t generation) {
        if (!context) {
            return;
        }
        QMetaObject::invokeMethod(
            context,
            [pipeline, generation, pipe]() {
                if (!pipeline) {
                    return;
                }
                if (generation == pipeline->m_fadingGeneration) {
                    pipeline->onFadingVoiceEnded(pipe, QString());
                }
            },
            Qt::QueuedConnection);
    };
    notifiers.pauseFadeFinished = [pipeline, context](std::uint64_t generation, std::uint32_t token) {
        if (!context) {
            return;
        }
        QMetaObject::invokeMethod(
            context,
            [pipeline, generation, token]() {
                if (!pipeline) {
                    return;
                }
                if (generation == pipeline->m_primaryGeneration && pipeline->m_primary && pipeline->m_primary->finishPauseFade(token)) {
                    pipeline->pause();
                }
            },
            Qt::QueuedConnection);
    };

    return std::make_unique<Voice>(pipe, generation, std::move(notifiers));
}

void PlaybackPipeline::connectStreamSignals(AudioSinkStream *stream, std::uint64_t generation, Pipe<float> *pipe, bool firstStream)
{
    // Generation checks instead of signal disconnection: a queued event can
    // still arrive after the voice it belongs to was replaced.
    connect(stream, &AudioSinkStream::errorOccurred, this, [this, generation, pipe](const QString &message) {
        if (generation == m_fadingGeneration) {
            // A fading-stream error is not player-fatal, but its decoder must
            // not remain blocked: destroy the voice and notify by pipe identity.
            onFadingVoiceEnded(pipe, message);
        } else if (generation == m_primaryGeneration) {
            Q_EMIT errorOccurred(message);
        }
    });
    connect(stream, &AudioSinkStream::drained, this, [this, generation]() {
        if (generation == m_primaryGeneration) {
            Q_EMIT drained();
        }
    });
    connect(stream, &AudioSinkStream::externalVolumeChanged, this, [this, generation](float linearGain) {
        if (generation == m_primaryGeneration) {
            onExternalVolumeChanged(linearGain);
        }
    });
    connect(stream, &AudioSinkStream::externalVolumeRestored, this, [this, generation, firstStream](float linearGain) {
        // A startup restored volume is adopted only for the pipeline's first
        // primary stream; replacement/crossfade streams must not re-restore
        // an old per-node value over the user's current volume.
        if (firstStream && generation == m_primaryGeneration) {
            onExternalVolumeRestored(linearGain);
        }
    });
    connect(stream, &AudioSinkStream::externalMutedChanged, this, [this, generation](bool muted) {
        if (generation == m_primaryGeneration) {
            setMuted(muted);
        }
    });
}

void PlaybackPipeline::open(int sampleRate, int channels)
{
    if (!m_primary || sampleRate <= 0 || channels <= 0) {
        return;
    }

    // Tear down any existing stream first so the format change and pre-stream
    // setup below run with the audio callback quiesced (createStream() starts
    // the audio callback thread immediately).
    if (!m_primary->closeStream()) {
        std::ignore = replacePrimaryVoice(m_primary->pipe(), std::chrono::milliseconds{0}, std::chrono::milliseconds{0});
        Q_EMIT errorOccurred(QStringLiteral("Audio callback did not quiesce on stream close"));
        return;
    }

    // If a fading voice previously held the FFT tap (stop fade), hand it back
    // to the primary voice before opening a primary stream so only one producer
    // ever writes to the SPSC FFT pipe.
    if (m_fadingOwnsFftTap) {
        m_fadingOwnsFftTap = false;
        if (m_fading) {
            m_fading->setFftPipe(nullptr);
        }
        if (m_fftPipe && !m_primary->isPoisoned()) {
            m_primary->setFftPipe(m_fftPipe);
        }
    }

    m_primary->setFormat(sampleRate, channels);
    m_primary->preAllocate(m_sink->preferredCallbackSamples(sampleRate, channels));
    m_primary->configureFadeIn(m_primary->pendingFadeIn());

    const bool firstStream = m_firstStream;
    const StreamVolumeInit volumeInit{
        .linearGain = m_gainSetByPipeline ? std::optional(sliderToLinearGain(m_volume)) : std::nullopt,
        .muted = m_muted,
    };
    auto created = m_sink->createStream(sampleRate, channels, *m_primary, volumeInit);
    if (!created) {
        const QString message = created.error();
        syncAudioActive();
        if (m_fading) {
            // Keep the failure local: the player aborts the fading voice and
            // retries the primary stream as the only remaining stream.
            qCWarning(dragonMediaBackendAudio) << "primary stream creation failed during a crossfade, retrying solo:" << message;
            return;
        }
        qCWarning(dragonMediaBackendAudio) << "primary stream creation failed:" << message;
        Q_EMIT errorOccurred(message);
        return;
    }
    std::unique_ptr<AudioSinkStream> stream = std::move(created.value());

    connectStreamSignals(stream.get(), m_primary->generation(), m_primary->pipe(), firstStream);
    m_firstStream = false;

    m_primary->setStream(std::move(stream));
    syncAudioActive();
}

bool PlaybackPipeline::close()
{
    const bool closed = !m_primary || m_primary->closeStream();
    syncAudioActive();
    return closed;
}

void PlaybackPipeline::pause(std::chrono::milliseconds fadeOut)
{
    if (fadeOut > std::chrono::milliseconds{0} && m_primary && m_primary->stream() && !m_primary->stream()->isPaused()) {
        m_primary->beginPauseFadeOut(fadeOut);
        return;
    }
    if (m_primary && m_primary->stream()) {
        m_primary->stream()->pause();
    }
    if (m_fading && m_fading->stream()) {
        m_fading->stream()->pause();
    }
    syncAudioActive();
}

void PlaybackPipeline::resume()
{
    if (m_primary) {
        m_primary->cancelPauseFade();
    }
    if (m_primary && m_primary->stream()) {
        m_primary->stream()->resume();
    }
    if (m_fading && m_fading->stream()) {
        m_fading->stream()->resume();
    }
    syncAudioActive();
}

void PlaybackPipeline::clearStream()
{
    if (m_primary && m_primary->stream()) {
        m_primary->stream()->clearStream();
    }
}

qint64 PlaybackPipeline::deviceQueuedSamples() const
{
    return (m_primary && m_primary->stream()) ? m_primary->stream()->deviceQueuedSamples() : 0;
}

bool PlaybackPipeline::isPaused() const
{
    if (m_primary && m_primary->stream()) {
        return m_primary->stream()->isPaused();
    }
    return m_fading && m_fading->stream() && m_fading->stream()->isPaused();
}

bool PlaybackPipeline::isAudioActive() const
{
    const bool primaryActive = m_primary && m_primary->stream() && !m_primary->stream()->isPaused();
    const bool fadingActive = m_fading && m_fading->stream() && !m_fading->stream()->isPaused();
    return primaryActive || fadingActive;
}

void PlaybackPipeline::syncAudioActive()
{
    const bool active = isAudioActive();
    if (m_lastAudioActive != active) {
        m_lastAudioActive = active;
        Q_EMIT audioActiveChanged(active);
    }
}

std::optional<std::chrono::microseconds> PlaybackPipeline::audioBufferDuration() const
{
    return (m_primary && m_primary->stream()) ? m_primary->stream()->audioBufferDuration() : std::nullopt;
}

int PlaybackPipeline::audioBufferFrames() const
{
    return (m_primary && m_primary->stream()) ? m_primary->stream()->audioBufferFrames() : -1;
}

void PlaybackPipeline::setAudioPipe(Pipe<float> *pipe)
{
    Q_ASSERT(!m_primary || !m_primary->stream());
    destroyFadingVoice();
    std::ignore = replacePrimaryVoice(pipe, std::chrono::milliseconds{0}, std::chrono::milliseconds{0});
}

void PlaybackPipeline::setFftPipe(Pipe<PcmBlock> *pipe)
{
    m_fftPipe = pipe;
    if (pipe == nullptr) {
        if (m_primary) {
            m_primary->setFftPipe(nullptr);
        }
        if (m_fading) {
            m_fading->setFftPipe(nullptr);
        }
        return;
    }

    if (m_fadingOwnsFftTap && m_fading) {
        if (m_primary) {
            m_primary->setFftPipe(nullptr);
        }
        if (!m_fading->isPoisoned()) {
            m_fading->setFftPipe(pipe);
        }
    } else {
        if (m_fading) {
            m_fading->setFftPipe(nullptr);
        }
        if (m_primary && !m_primary->isPoisoned()) {
            m_primary->setFftPipe(pipe);
        }
    }
}

void PlaybackPipeline::clearFftPipe(const Pipe<PcmBlock> *pipe)
{
    if (m_fftPipe == pipe) {
        setFftPipe(nullptr);
    }
}

std::uint64_t PlaybackPipeline::setPositionOffset(std::chrono::milliseconds offset,
                                                  Pipe<float> *primaryPipe,
                                                  std::chrono::milliseconds fadeInDuration,
                                                  std::optional<float> replayGain)
{
    if (!m_primary) {
        return 0;
    }

    // Any seek or hard switch abandons an active crossfade so its stream is
    // quiesced and its pipe is no longer read before the caller reuses slots.
    destroyFadingVoice();

    // Hard switch: a different, non-null pipe. The player has already
    // stopped both old sessions; destroy both voices and construct a
    // replacement pending voice around the new pipe. Its stream is opened
    // once the current format is known.
    if (primaryPipe != nullptr && primaryPipe != m_primary->pipe()) {
        return replacePrimaryVoice(primaryPipe, offset, fadeInDuration, replayGain);
    }

    Voice &primary = *m_primary;
    if (primary.stream() == nullptr || primary.stream()->isPaused() || primary.isPauseFadePending()) {
        // Flush synchronously with the callback quiesced: no deferred switch
        // can be armed with no consumer, so the gate can never spin closed
        // waiting for a callback that will not run. If closeStream() fails
        // (or the voice is already poisoned), treat it as a hard switch so
        // runFlushQuiesced() never mutates state under a stuck callback.
        if (!primary.closeStream()) {
            return replacePrimaryVoice(primary.pipe(), offset, fadeInDuration, replayGain);
        }
        syncAudioActive();
        primary.clock().setPositionOffset(offset);
        primary.setPendingFadeIn(fadeInDuration);
        return primary.runFlushQuiesced(fadeInDuration, replayGain);
    }

    primary.clock().setPositionOffset(offset);
    primary.setPendingFadeIn(fadeInDuration);

    // Deferred flush: consumed by the next render callback. The epoch is
    // minted at staging, and the producers stay gated until the flush
    // publishes the new stream under it.
    return primary.stageFlush(fadeInDuration, replayGain);
}

void PlaybackPipeline::setPrimaryReplayGain(float linearGain) noexcept
{
    if (m_primary) {
        m_primary->setReplayGain(linearGain);
    }
}

void PlaybackPipeline::setFadingReplayGain(float linearGain) noexcept
{
    if (m_fading) {
        m_fading->setReplayGain(linearGain);
    }
}

std::uint64_t PlaybackPipeline::armCrossfade(Pipe<float> *fadingPipe,
                                             Pipe<float> *newPrimaryPipe,
                                             std::chrono::milliseconds fadeOutDuration,
                                             std::chrono::milliseconds fadeInDuration,
                                             float incomingReplayGain)
{
    return armCrossfadeInternal(fadingPipe, newPrimaryPipe, fadeOutDuration, fadeInDuration, incomingReplayGain, false);
}

std::uint64_t PlaybackPipeline::armStopFade(Pipe<float> *fadingPipe, Pipe<float> *newPrimaryPipe, std::chrono::milliseconds fadeOutDuration)
{
    return armCrossfadeInternal(fadingPipe, newPrimaryPipe, fadeOutDuration, std::chrono::milliseconds{0}, 1.0f, true);
}

std::uint64_t PlaybackPipeline::armCrossfadeInternal(Pipe<float> *fadingPipe,
                                                     Pipe<float> *newPrimaryPipe,
                                                     std::chrono::milliseconds fadeOutDuration,
                                                     std::chrono::milliseconds fadeInDuration,
                                                     float incomingReplayGain,
                                                     bool keepFftOnFading)
{
    if (m_primary == nullptr || m_primary->isPoisoned() || newPrimaryPipe == nullptr || m_primary->pipe() == newPrimaryPipe
        || (fadingPipe != nullptr && fadingPipe != m_primary->pipe())) {
        return setPositionOffset(std::chrono::milliseconds{0}, newPrimaryPipe, fadeInDuration, incomingReplayGain);
    }
    if (m_fading) {
        // Production never reaches this: the player hard-switches when a
        // crossfade is already active.
        destroyFadingVoice();
    }

    auto incoming = makeVoice(newPrimaryPipe);
    incoming->setPendingFadeIn(fadeInDuration);
    incoming->setInitialReplayGain(incomingReplayGain);
    // Publish the initial clock state synchronously (quiesced initialization,
    // not an audio-thread latch): the gate is open afterwards, so the decoder
    // may fill the incoming pipe while loading completes. No backend stream
    // exists for the incoming voice yet.
    const auto epoch = incoming->publishInitialStream(std::chrono::milliseconds{0});

    m_primary->demoteToFading(incoming->crossfadeLink(), fadeOutDuration, fadeInDuration > std::chrono::milliseconds{0});

    // For a stop fade-out, the incoming primary is an idle stream-less voice,
    // so the fading voice keeps the single FFT attachment until the fade ends.
    // For a track-to-track crossfade, move the attachment to the incoming
    // primary under the writer guard so the two voices never share the SPSC pipe.
    m_fadingOwnsFftTap = keepFftOnFading;
    if (m_fftPipe && !keepFftOnFading) {
        m_primary->setFftPipe(nullptr);
        incoming->setFftPipe(m_fftPipe);
    }

    {
        std::scoped_lock lock(m_primaryVoiceMutex);
        m_fading = std::move(m_primary);
        m_fadingGeneration = m_fading->generation();
        m_primaryGeneration = incoming->generation();
        m_primary = std::move(incoming);
    }
    syncAudioActive();
    return epoch;
}

void PlaybackPipeline::reset()
{
    destroyFadingVoice();

    if (m_primary) {
        if (!m_primary->closeStream()) {
            std::ignore = replacePrimaryVoice(m_primary->pipe(), std::chrono::milliseconds{0}, std::chrono::milliseconds{0});
            return;
        }
        // Reset the primary voice in place (with its callback quiesced): the
        // full clock reset un-sticks a stale Claimed/Emitted EOS so the next
        // stream can arm end-of-stream again, while the voice keeps its pipe
        // and format and the clock preserves its producer epoch and sample
        // counters for diagnostics. Bump generation so queued invocations
        // from before reset() are dropped.
        m_primary->resetForTeardown();
        const std::uint64_t freshGen = m_nextVoiceGeneration++;
        m_primary->setGeneration(freshGen);
        m_primaryGeneration = freshGen;
    }
    syncAudioActive();
}

float PlaybackPipeline::volume() const
{
    return m_volume;
}

void PlaybackPipeline::setVolume(float volume)
{
    if (!std::isfinite(volume)) {
        return;
    }
    float clampedVolume = std::clamp(volume, 0.0f, 1.0f);
    if (qAbs(m_volume - clampedVolume) < 0.001f) {
        return;
    }
    m_volume = clampedVolume;
    m_gainSetByPipeline = true;
    applyGainToVoices();
    Q_EMIT volumeChanged();
}

bool PlaybackPipeline::muted() const
{
    return m_muted;
}

void PlaybackPipeline::setMuted(bool muted)
{
    if (m_muted == muted) {
        return;
    }
    m_muted = muted;
    if (m_primary && m_primary->stream()) {
        m_primary->stream()->setMuted(muted);
    }
    if (m_fading && m_fading->stream()) {
        m_fading->stream()->setMuted(muted);
    }
    Q_EMIT mutedChanged(m_muted);
}

void PlaybackPipeline::applyGainToVoices()
{
    const float gain = sliderToLinearGain(m_volume);
    if (m_primary && m_primary->stream()) {
        m_primary->stream()->setGain(gain);
    }
    if (m_fading && m_fading->stream()) {
        m_fading->stream()->setGain(gain);
    }
}

void PlaybackPipeline::onExternalVolumeChanged(float linearGain)
{
    setVolume(linearGainToSlider(linearGain));
}

void PlaybackPipeline::onExternalVolumeRestored(float linearGain)
{
    const float volume = linearGainToSlider(linearGain);
    qCDebug(dragonMediaBackendAudio) << "PlaybackPipeline: adopted server-restored volume:" << volume << "(linear gain:" << linearGain << ")";
    m_volume = std::clamp(volume, 0.0f, 1.0f);
}

std::chrono::milliseconds PlaybackPipeline::position() const
{
    if (!m_primary) {
        return std::chrono::milliseconds{0};
    }
    const StreamClock &clock = m_primary->clock();
    const int channels = clock.currentChannels();
    const int sampleRate = clock.currentSampleRate();
    const auto offset = clock.positionOffset();
    if (channels <= 0 || sampleRate <= 0) {
        return offset;
    }

    // Until the audio callback thread has consumed the staged flush,
    // trackSamplesRendered still counts pre-seek samples already played out.
    // Report just the new offset in that window.
    if (clock.isSwitchArmed()) {
        return offset;
    }

    qint64 written = clock.trackSamplesRendered();

    const qint64 queued = deviceQueuedSamples();
    if (queued > 0) {
        written = std::max(qint64{0}, written - queued);
    }

    const qint64 frameCount = written / channels;
    return std::chrono::milliseconds{frameCount * 1000 / sampleRate} + offset;
}

void PlaybackPipeline::destroyVoices()
{
    destroyFadingVoice();
    std::unique_ptr<Voice> primary;
    {
        std::scoped_lock lock(m_primaryVoiceMutex);
        m_primaryGeneration = 0;
        primary = std::move(m_primary);
    }
    dropVoice(std::move(primary));
    syncAudioActive();
}

void PlaybackPipeline::destroyFadingVoice()
{
    if (!m_fading) {
        m_fadingOwnsFftTap = false;
        return;
    }
    const bool returnFftTap = m_fadingOwnsFftTap;
    m_fadingOwnsFftTap = false;
    m_fadingGeneration = 0;
    dropVoice(std::move(m_fading));
    if (returnFftTap && m_fftPipe && m_primary && !m_primary->isPoisoned()) {
        m_primary->setFftPipe(m_fftPipe);
    }
    syncAudioActive();
}

void PlaybackPipeline::dropVoice(std::unique_ptr<Voice> voice)
{
    if (!voice) {
        return;
    }
    // Detach the FFT tap before closing or leaking the stream so even a
    // zombie voice cannot write into m_fftPipe concurrently with its successor.
    voice->setFftPipe(nullptr);
    if (!voice->closeStream()) {
        // The backend leaked its native stream with a stuck callback that
        // still renders from this voice: leak the whole voice instead of
        // freeing the renderer underneath it.
        qCCritical(dragonMediaBackendAudio) << "audio callback did not quiesce; leaking the voice (zombie state) to avoid a use-after-free";
        std::ignore = voice.release();
        return;
    }
    // ~Voice detaches the FFT tap, closes the stream, and destroys the
    // channel and the clock in a valid order (the pipe owner drains the pipe).
    voice.reset();
}

std::uint64_t PlaybackPipeline::replacePrimaryVoice(Pipe<float> *pipe,
                                                    std::chrono::milliseconds offset,
                                                    std::chrono::milliseconds fadeInDuration,
                                                    std::optional<float> replayGain)
{
    Pipe<PcmBlock> *const fftPipe = m_fftPipe;
    m_fftPipe = nullptr;
    if (m_primary) {
        m_primary->setFftPipe(nullptr);
    }

    auto voice = makeVoice(pipe);
    voice->setPendingFadeIn(fadeInDuration);
    if (replayGain.has_value()) {
        voice->setInitialReplayGain(*replayGain);
    }
    const auto epoch = voice->publishInitialStream(offset);
    if (fftPipe) {
        m_fftPipe = fftPipe;
        if (!m_fadingOwnsFftTap) {
            voice->setFftPipe(fftPipe);
        }
    }

    std::unique_ptr<Voice> oldPrimary;
    {
        std::scoped_lock lock(m_primaryVoiceMutex);
        oldPrimary = std::move(m_primary);
        m_primaryGeneration = voice->generation();
        m_primary = std::move(voice);
    }
    dropVoice(std::move(oldPrimary));
    syncAudioActive();
    return epoch;
}

void PlaybackPipeline::onFadingVoiceEnded(Pipe<float> *pipe, const QString &error)
{
    if (m_fading && m_fading->pipe() == pipe) {
        destroyFadingVoice();
    }
    if (m_fadingVoiceEndedCallback) {
        m_fadingVoiceEndedCallback(pipe, error);
    }
}
