/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "voice.h"
#include "cppcompat.h"
#include "fft/pcmblock.h"
#include "player/pipe.h"
#include "sink/dragonmediabackend_audio_logging.h"

#include <QScopeGuard>

#include <algorithm>
#include <ranges>
#include <thread>

using namespace std::chrono_literals;

Voice::Voice(Pipe<float> *pipe, std::uint64_t generation, Notifiers notifiers)
    : AudioSinkStreamRenderer()
    , m_channel(pipe)
    , m_generation(generation)
    , m_notifiers(std::move(notifiers))
    , m_crossfadeLink(std::make_shared<CrossfadeLink>())
{
    // The link starts dormant: no outgoing voice is holding or fading. It
    // becomes live when this voice is the incoming of an armed crossfade
    // (demoteToFading resets it on the outgoing voice).
    m_crossfadeLink->incomingStarted.store(true, std::memory_order_relaxed);
    m_crossfadeLink->outgoingActive.store(false, std::memory_order_relaxed);

    StreamClock::EventHandlers handlers;
    handlers.trackStarted = [this](const StreamBoundary &boundary, qint64 initialTrackSamples) {
        if (m_collectingCrossedGains) {
            if (m_crossedGainCount < m_crossedGains.size()) {
                m_crossedGains[m_crossedGainCount++] = GainChange{
                    .overshoot = initialTrackSamples > 0 ? static_cast<std::size_t>(initialTrackSamples) : 0,
                    .replayGain = boundary.replayGain,
                };
            } else {
                m_pcmProcessor.setReplayGain(boundary.replayGain);
            }
        } else {
            m_pcmProcessor.setReplayGain(boundary.replayGain);
        }
        if (m_notifiers.trackStarted && m_role.load(std::memory_order_relaxed) == Role::Primary) {
            m_notifiers.trackStarted(m_generation.load(std::memory_order_acquire), boundary.trackId, boundary.duration, boundary.epoch);
        }
    };
    handlers.formatChangeRequired = [this](int sampleRate, int channels, std::uint64_t epoch) {
        if (m_notifiers.formatChangeRequired && m_role.load(std::memory_order_relaxed) == Role::Primary) {
            m_notifiers.formatChangeRequired(m_generation.load(std::memory_order_acquire), sampleRate, channels, epoch);
        }
    };
    m_clock.setEventHandlers(std::move(handlers));
}

Voice::~Voice()
{
    setFftPipe(nullptr);

    // Close the backend stream and quiesce its audio callback while this
    // object is still complete: the stream's own destructor must never be
    // the first close (a base-class virtual call there is a pure-virtual
    // abort for backends with defaulted destructors).
    if (m_stream) {
        std::ignore = m_stream->close();
    }

    // A fading voice must not leave its link claiming an active outgoing
    // (it would suppress primary underruns forever).
    if (m_role.load(std::memory_order_relaxed) == Role::Fading) {
        if (auto *link = m_demotedLink.load(std::memory_order_relaxed)) {
            link->outgoingActive.store(false, std::memory_order_release);
        }
    }
}

std::uint64_t Voice::publishInitialStream(std::chrono::milliseconds positionOffset)
{
    const auto epoch = m_clock.reserveEpoch();
    m_clock.armSwitch();
    m_clock.setPositionOffset(positionOffset);
    m_clock.beginStream(epoch);
    return epoch;
}

void Voice::setPendingFadeIn(std::chrono::milliseconds duration) noexcept
{
    m_pendingFadeIn = std::max<std::chrono::milliseconds>(0ms, duration);
}

std::chrono::milliseconds Voice::pendingFadeIn() const noexcept
{
    return m_pendingFadeIn;
}

void Voice::setInitialReplayGain(float linearGain) noexcept
{
    m_pcmProcessor.setReplayGain(linearGain);
}

void Voice::setReplayGain(float linearGain) noexcept
{
    m_stagedFlush.updateReplayGainIfPending(linearGain);
    m_pcmProcessor.setReplayGain(linearGain);
}

float Voice::replayGain() const noexcept
{
    return m_pcmProcessor.replayGain();
}

void Voice::setFormat(int sampleRate, int channels)
{
    m_clock.setFormat(sampleRate, channels);
    m_clock.resetTrackSamplesRendered();
    m_channel.onFormatReopen(sampleRate);
}

AudioSinkStream *Voice::stream() const noexcept
{
    return m_stream.get();
}

void Voice::configureFadeIn(std::chrono::milliseconds fadeIn)
{
    m_channel.configureFadeIn(fadeIn, m_clock.currentSampleRate());
}

void Voice::setStream(std::unique_ptr<AudioSinkStream> stream)
{
    m_stream = std::move(stream);
    m_pendingFadeIn = std::chrono::milliseconds{0};
}

void Voice::installStream(std::unique_ptr<AudioSinkStream> stream, std::chrono::milliseconds fadeIn)
{
    configureFadeIn(fadeIn);
    setStream(std::move(stream));
}

bool Voice::closeStream()
{
    if (m_stream && !m_stream->close()) {
        std::ignore = m_stream.release();
        m_poisoned = true;
        return false;
    }
    m_stream.reset();
    return !m_poisoned;
}

std::uint64_t Voice::stageFlush(std::chrono::milliseconds fadeIn, std::optional<float> replayGain)
{
    const auto epoch = m_clock.reserveEpoch();
    m_clock.armSwitch();
    m_stagedFlush.store(epoch, fadeIn, replayGain);
    return epoch;
}

std::uint64_t Voice::runFlushQuiesced(std::chrono::milliseconds fadeIn, std::optional<float> replayGain)
{
    m_lastFadeOutToken = m_stagedFadeOut.publishCancel();
    m_channel.resetFadeOut();
    const auto epoch = stageFlush(fadeIn, replayGain);
    consumePendingFlush();
    return epoch;
}

bool Voice::isFlushPending() const noexcept
{
    return m_stagedFlush.isPending();
}

void Voice::resetForTeardown()
{
    // Discard any flush staged for a callback that will never run, and the
    // pending fade-in / fade-out of a stream that was never opened.
    m_stagedFlush.clear();
    m_lastFadeOutToken = m_stagedFadeOut.publishCancel();
    m_pendingFadeIn = std::chrono::milliseconds{0};
    m_channel.resetFadeIn();
    m_channel.resetFadeOut();
    m_pcmProcessor.reset();
    m_clock.resetTrackSamplesRendered();
    m_clock.reset();
}

void Voice::demoteToFading(std::shared_ptr<CrossfadeLink> link, std::chrono::milliseconds fadeOut, bool incomingHasFadeIn)
{
    if (link == nullptr) {
        return;
    }

    // (Re)publish the link as live: the incoming track has not produced a
    // sample yet, and the outgoing voice is holding or fading from now on.
    link->incomingStarted.store(false, std::memory_order_release);
    link->outgoingActive.store(true, std::memory_order_release);

    CrossfadeLink *const rawLink = link.get();
    m_demotedLinkOwner = std::move(link);
    m_demotedLink.store(rawLink, std::memory_order_release);
    std::ignore = m_stagedFadeOut.publishFadeOut(std::max<std::chrono::milliseconds>(0ms, fadeOut), incomingHasFadeIn);
    m_role.store(Role::Fading, std::memory_order_release);
}

std::uint32_t Voice::beginPauseFadeOut(std::chrono::milliseconds duration) noexcept
{
    return m_stagedFadeOut.publishFadeOut(std::max<std::chrono::milliseconds>(0ms, duration), false);
}

void Voice::cancelPauseFade() noexcept
{
    std::ignore = m_stagedFadeOut.publishCancel();
}

bool Voice::finishPauseFade(std::uint32_t token) noexcept
{
    return m_stagedFadeOut.tryFinishPauseFade(token);
}

bool Voice::isPauseFadePending() const noexcept
{
    return m_role.load(std::memory_order_acquire) == Role::Primary && m_stagedFadeOut.isPauseFadePending();
}

std::span<const float> Voice::render(std::size_t maxSamples, std::chrono::microseconds estimatedPts)
{
    const Role role = m_role.load(std::memory_order_acquire);
    consumePendingFlush(role == Role::Primary);
    consumeFadeOutCommand(role);

    if (role == Role::Primary && m_channel.fadeOutPhase() == VoiceChannel::FadeOutPhase::HoldingSilence) {
        return {};
    }

    const int channels = std::max(1, m_clock.currentChannels());
    const auto ch = static_cast<std::size_t>(channels);

    std::size_t budget = (maxSamples / ch) * ch;
    if (budget == 0) {
        return {};
    }
    if (!m_clock.prepareReadBudget(budget)) {
        if (role == Role::Fading) {
            m_channel.configureFadeOut({});
            checkFadingFinished();
        } else if (m_channel.fadeOutPhase() == VoiceChannel::FadeOutPhase::FadingOut) {
            completePrimaryPauseFade();
        }
        return {};
    }
    if (budget == 0) {
        return {};
    }

    const bool holdForSlowLoad = (role == Role::Fading) && crossfadeHoldForSlowLoad();
    const bool primaryPauseFading = (role == Role::Primary) && (m_channel.fadeOutPhase() == VoiceChannel::FadeOutPhase::FadingOut);
    if (role == Role::Fading) {
        budget = m_channel.fadeOutBudgetSamples(budget, channels, holdForSlowLoad);
        if (budget == 0) {
            checkFadingFinished();
            return {};
        }
    } else if (primaryPauseFading) {
        budget = m_channel.fadeOutBudgetSamples(budget, channels, false);
        if (budget == 0) {
            completePrimaryPauseFade();
            return {};
        }
    }
    ensureRenderStorage(budget);

    const std::size_t read = m_channel.pull(renderSpan(budget), budget);
    if (read > 0) {
        m_clock.noteSamplesRead(read);
        m_crossedGainCount = 0;
        m_collectingCrossedGains = true;
        const bool crossed = m_clock.advanceBoundariesAfterRead();
        m_collectingCrossedGains = false;
        if (!crossed) {
            m_clock.noteSamplesRendered(read);
        }

        const int sampleRate = m_clock.currentSampleRate();
        const auto pcm = renderSpan(read);
        if (m_crossedGainCount == 0) {
            m_pcmProcessor.render(pcm, sampleRate, channels);
        } else {
            std::size_t pos = 0;
            for (std::size_t i = 0; i < m_crossedGainCount; ++i) {
                const auto &change = m_crossedGains[i];
                const std::size_t offset = (change.overshoot <= read) ? (read - change.overshoot) : 0;
                const std::size_t split = std::clamp(offset, pos, read);
                if (split > pos) {
                    m_pcmProcessor.render(pcm.subspan(pos, split - pos), sampleRate, channels);
                    pos = split;
                }
                m_pcmProcessor.setReplayGain(change.replayGain);
            }
            if (pos < read) {
                m_pcmProcessor.render(pcm.subspan(pos, read - pos), sampleRate, channels);
            }
        }

        if (role == Role::Primary) {
            m_channel.applyFadeIn(pcm, read, channels);
            if (primaryPauseFading) {
                m_channel.applyFadeOut(pcm, read, channels, false);
            }
            // First non-empty render: the outgoing slow-load hold may end.
            m_crossfadeLink->incomingStarted.store(true, std::memory_order_release);
            forwardToFft(pcm, estimatedPts);
        } else {
            m_channel.applyFadeOut(pcm, read, channels, holdForSlowLoad);
            forwardToFft(pcm, estimatedPts);
        }
    } else if (role == Role::Fading) {
        if (!m_channel.producerDone()) {
            // The hold and fade budgets advance on real unpaused callback
            // quanta even when the retiring pipe is starved.
            m_channel.advanceFadeOutOverSilence(budget, channels, holdForSlowLoad);
        }
    } else if (primaryPauseFading) {
        if (!m_channel.producerDone()) {
            m_channel.advanceFadeOutOverSilence(budget, channels, false);
        }
    } else {
        noteUnderrunIfUnexpected();
    }

    if (role == Role::Fading) {
        checkFadingFinished();
    } else if (primaryPauseFading) {
        checkPrimaryPauseFadeFinished();
    }

    return std::span<const float>{m_renderBuffer}.first(read);
}

bool Voice::endOfStreamPending() const
{
    if (m_role.load(std::memory_order_acquire) == Role::Primary
        && (m_channel.fadeOutPhase() != VoiceChannel::FadeOutPhase::None || m_stagedFadeOut.isPauseFadePending())) {
        return false;
    }
    return m_clock.endOfStreamPending();
}

bool Voice::endOfStreamArmed() const
{
    return m_clock.endOfStreamArmed();
}

bool Voice::tryClaimDrained()
{
    return m_clock.tryClaimDrained();
}

bool Voice::takeDrainedEmission()
{
    return m_clock.takeDrainedEmission();
}

void Voice::setFftPipe(Pipe<PcmBlock> *pipe)
{
    m_fftPipe.store(pipe, std::memory_order_seq_cst);
    if (pipe == nullptr) {
        while (m_fftWriters.load(std::memory_order_seq_cst) > 0) {
            std::this_thread::yield();
        }
    }
}

void Voice::preAllocate(std::size_t maxSamples)
{
    constexpr std::size_t kMinAllocation = 16384;
    const std::size_t allocation = std::max(maxSamples, kMinAllocation);
    m_renderBuffer.resize(allocation);
}

void Voice::consumePendingFlush(bool applyFadeIn)
{
    if (const auto cmd = m_stagedFlush.take()) {
        consumeFlushBody(cmd->epoch, cmd->fadeIn, cmd->replayGain, applyFadeIn);
    }
}

void Voice::consumeFlushBody(std::uint64_t epoch, std::chrono::milliseconds fadeIn, std::optional<float> replayGain, bool applyFadeIn)
{
    m_channel.drainPipe();
    m_channel.resetFadeIn();
    m_channel.resetFadeOut();
    if (replayGain.has_value()) {
        m_pcmProcessor.setReplayGain(*replayGain);
    }
    if (applyFadeIn && fadeIn > 0ms) {
        m_channel.configureFadeIn(fadeIn, m_clock.currentSampleRate());
    }

    // The staged position offset survives a flush (it encodes the seek
    // target); only publishInitialStream resets it (new track from zero).
    m_clock.beginStream(epoch);
}

void Voice::consumeFadeOutCommand(Role role)
{
    const auto cmd = m_stagedFadeOut.load();
    if (cmd.token == m_lastFadeOutToken) {
        return;
    }
    m_lastFadeOutToken = cmd.token;

    switch (cmd.action) {
    case StagedFadeOut::Action::None:
        break;
    case StagedFadeOut::Action::Cancel:
        m_channel.resetFadeOut();
        break;
    case StagedFadeOut::Action::FadeOut: {
        FadeOutEnvelope::Config config;
        config.duration = cmd.duration;
        config.holdMax = cmd.incomingHasFadeIn ? kSlowLoadHoldMax : 0ms;
        config.initialGain = m_channel.currentGain();
        config.incomingHasFadeIn = cmd.incomingHasFadeIn;
        config.sampleRate = m_clock.currentSampleRate();
        m_channel.configureFadeOut(config);
        if (role == Role::Primary && m_channel.fadeOutPhase() == VoiceChannel::FadeOutPhase::None) {
            completePrimaryPauseFade();
        }
        break;
    }
    }
}

bool Voice::crossfadeHoldForSlowLoad() const noexcept
{
    const auto *link = m_demotedLink.load(std::memory_order_acquire);
    return link != nullptr && !link->incomingStarted.load(std::memory_order_acquire);
}

void Voice::noteUnderrunIfUnexpected()
{
    const bool inInitialFadeLoad = m_channel.isWaitingForFirstSample() && m_clock.streamSamplesRead() == 0;
    // The primary (incoming) voice owns the link; an active outgoing voice
    // suppresses loading-starvation underruns while it holds or fades.
    const bool outgoingStillActive = m_crossfadeLink->outgoingActive.load(std::memory_order_acquire);
    if (!m_clock.endOfStreamPending() && !outgoingStillActive && !inInitialFadeLoad) {
        m_clock.noteUnderrun();
    }
}

void Voice::checkFadingFinished()
{
    if (m_fadingFinishedPosted.load(std::memory_order_acquire)) {
        return;
    }

    const bool pipeDrained = m_channel.producerDone() && m_channel.pipe() != nullptr && m_channel.pipe()->consumer().ready() == 0;
    if (!m_channel.isFadeOutActive() || pipeDrained) {
        if (auto *link = m_demotedLink.load(std::memory_order_acquire)) {
            link->outgoingActive.store(false, std::memory_order_release);
        }
        if (m_fadingFinishedPosted.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        if (m_notifiers.fadingFinished) {
            m_notifiers.fadingFinished(m_generation.load(std::memory_order_acquire));
        }
    }
}

void Voice::completePrimaryPauseFade()
{
    m_channel.enterHoldingSilence();
    if (m_notifiers.pauseFadeFinished) {
        m_notifiers.pauseFadeFinished(m_generation.load(std::memory_order_acquire), m_lastFadeOutToken);
    }
}

void Voice::checkPrimaryPauseFadeFinished()
{
    if (m_channel.fadeOutPhase() != VoiceChannel::FadeOutPhase::FadingOut) {
        return;
    }
    const bool pipeDrained = m_channel.producerDone() && m_channel.pipe() != nullptr && m_channel.pipe()->consumer().ready() == 0;
    if (!m_channel.isFadeOutActive() || pipeDrained) {
        completePrimaryPauseFade();
    }
}

void Voice::forwardToFft(std::span<const float> pcm, std::chrono::microseconds pts)
{
    m_fftWriters.fetch_add(1, std::memory_order_seq_cst);
    const auto guard = qScopeGuard([this]() {
        m_fftWriters.fetch_sub(1, std::memory_order_seq_cst);
    });

    auto *fftPipe = m_fftPipe.load(std::memory_order_seq_cst);
    if (fftPipe == nullptr || pcm.empty()) {
        return;
    }

    const int sampleRate = m_clock.currentSampleRate();
    const int channels = m_clock.currentChannels();

    auto chunks = pcm | compat::views::chunk(PcmBlock::MAX_SAMPLES);
    fftPipe->producer().writeSomeWith(std::ranges::size(chunks), [&](std::span<PcmBlock> fb1, std::span<PcmBlock> fb2) {
        auto chunkIt = chunks.begin();
        const auto chunkEnd = chunks.end();
        auto fillBlocks = [&](std::span<PcmBlock> dst) {
            for (auto &block : dst) {
                if (chunkIt == chunkEnd) {
                    break;
                }
                const auto chunk = *chunkIt;
                block.count = chunk.size();
                block.pts = pts;
                block.sampleRate = sampleRate;
                block.channels = channels;
                std::ranges::copy(chunk, block.samples.begin());
                ++chunkIt;
            }
        };
        fillBlocks(fb1);
        fillBlocks(fb2);
    });
}

void Voice::ensureRenderStorage(std::size_t budget)
{
    if (m_renderBuffer.size() < budget) {
        m_renderBuffer.resize(budget);
    }
}
