/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "streamclock.h"

#include "dragonmediabackend_audio_logging.h"

#include <algorithm>

StreamClock::StreamClock() = default;

StreamClock::~StreamClock() = default;

void StreamClock::setEventHandlers(EventHandlers handlers)
{
    m_handlers = std::move(handlers);
}

// --- Decode thread (producer) ---

bool StreamClock::boundaryTrackStart(std::uint32_t trackId,
                                     int sampleRate,
                                     int channels,
                                     std::optional<std::chrono::milliseconds> duration,
                                     std::uint64_t epochTag,
                                     float replayGain)
{
    StreamBoundary boundary;
    // Stamped with the epoch the producer observed before the write/promotion
    // this boundary belongs to (not the current one): if a flush superseded
    // the stream in between, the consumer's epoch check discards the boundary
    // instead of letting it fire in the new stream (a ghost boundary).
    boundary.epoch = epochTag;
    boundary.streamSample = m_producerState.samples();
    boundary.trackId = trackId;
    boundary.sampleRate = sampleRate;
    boundary.channels = channels;
    boundary.duration = duration;
    boundary.replayGain = replayGain;

    if (!m_boundaries.push(boundary)) {
        qCWarning(dragonMediaBackendAudio) << "boundary ring full; dropping track boundary (seek/flush the stream first)";
        return false;
    }
    return true;
}

bool StreamClock::boundaryEndOfStream(std::uint64_t epochTag)
{
    const auto snap = m_producerState.snapshot(std::memory_order_acquire);
    if (snap.epoch != epochTag) {
        // The stream was superseded before the EOS could be armed.
        return false;
    }
    return m_eos.arm(epochTag, snap.samples);
}

bool StreamClock::retractEndOfStream()
{
    return m_eos.retract(streamEpoch());
}

void StreamClock::samplesProduced(std::uint64_t epochTag, std::size_t count)
{
    m_producerState.addSamples(epochTag, count);
}

// --- Main thread (staging, format & control) ---

std::uint64_t StreamClock::reserveEpoch()
{
    return m_producerState.bumpEpoch();
}

void StreamClock::armSwitch()
{
    m_gate.arm();
}

void StreamClock::closeGate()
{
    if (m_gate.close() == ProducerGate::State::SwitchArmed) {
        qCWarning(dragonMediaBackendAudio) << "closeGate(): a switch request was staged; closing anyway (teardown path)";
    }
}

bool StreamClock::reopenIfIdle()
{
    return m_gate.reopenIfIdle();
}

void StreamClock::setPositionOffset(std::chrono::milliseconds offset)
{
    m_positionOffset.store(offset.count(), std::memory_order_release);
}

void StreamClock::setFormat(int sampleRate, int channels)
{
    m_format.store(sampleRate, channels);
}

bool StreamClock::takeDrainedEmission()
{
    return m_eos.takeEmission(streamEpoch());
}

// --- Audio callback thread ---

void StreamClock::beginStream(std::uint64_t epoch)
{
    if (m_producerState.epoch(std::memory_order_acquire) != epoch) {
        // Epochs reserved by refused or superseded stagings were skipped:
        // publishing rewinds the state to this request's epoch (with a zero
        // sample count) so producers stamping the request's tag are accepted.
        qCDebug(dragonMediaBackendAudio) << "beginStream: skipping reserved epoch" << m_producerState.epoch(std::memory_order_relaxed) << "back to" << epoch;
    }
    m_producerState.reset(epoch, 0);

    m_trackSamplesRendered.store(0, std::memory_order_release);
    m_streamSamplesRead.store(0, std::memory_order_release);
    m_boundaries.drain();

    // Must follow the epoch and read-count resets so readers observing None see
    // the new epoch's zeroed counters.
    m_eos.reset(epoch);
    m_formatChangePending.store(false, std::memory_order_relaxed);

    const auto previousGate = m_gate.publish();
    if (previousGate != ProducerGate::State::SwitchArmed) {
        if (previousGate == ProducerGate::State::Open) {
            // Concurrently reopened (a staged request was cancelled); the
            // epoch-tag contract keeps producers from writing stale samples,
            // so publishing is still safe.
            qCDebug(dragonMediaBackendAudio) << "beginStream: gate already Open at publish (concurrent cancel)";
        } else {
            qCWarning(dragonMediaBackendAudio) << "beginStream: unexpected gate state" << static_cast<int>(previousGate)
                                               << "at publish; leaving gate unchanged";
        }
    }
}

bool StreamClock::prepareReadBudget(std::size_t &budget)
{
    while (const StreamBoundary *boundary = m_boundaries.peek()) {
        if (boundary->epoch != streamEpoch()) {
            m_boundaries.pop();
            continue;
        }
        const std::uint64_t samplesRead = m_streamSamplesRead.load(std::memory_order_relaxed);
        if (samplesRead < boundary->streamSample) {
            clampBudgetToFormatChange(samplesRead, budget);
            break;
        }
        if (!hasFormat(boundary->sampleRate, boundary->channels)) {
            if (!m_formatChangePending.exchange(true, std::memory_order_acq_rel)) {
                const int sampleRate = boundary->sampleRate;
                const int channels = boundary->channels;
                const std::uint64_t boundaryEpoch = boundary->epoch;
                if (m_handlers.formatChangeRequired) {
                    m_handlers.formatChangeRequired(sampleRate, channels, boundaryEpoch);
                }
            }
            return false;
        }
        const StreamBoundary boundaryCopy = *boundary;
        m_boundaries.pop();
        fireTrackBoundary(boundaryCopy, 0);
    }
    return true;
}

bool StreamClock::advanceBoundariesAfterRead()
{
    bool crossed = false;
    while (const StreamBoundary *boundary = m_boundaries.peek()) {
        if (boundary->epoch != streamEpoch()) {
            m_boundaries.pop();
            continue;
        }
        const std::uint64_t samplesRead = m_streamSamplesRead.load(std::memory_order_relaxed);
        if (samplesRead < boundary->streamSample) {
            break;
        }
        if (!hasFormat(boundary->sampleRate, boundary->channels)) {
            break;
        }
        const StreamBoundary boundaryCopy = *boundary;
        m_boundaries.pop();
        fireTrackBoundary(boundaryCopy, static_cast<qint64>(samplesRead - boundaryCopy.streamSample));
        crossed = true;
    }
    return crossed;
}

void StreamClock::noteSamplesRead(std::size_t count)
{
    m_streamSamplesRead.fetch_add(count, std::memory_order_release);
}

void StreamClock::noteSamplesRendered(std::size_t count)
{
    m_trackSamplesRendered.fetch_add(static_cast<qint64>(count), std::memory_order_release);
}

bool StreamClock::tryClaimDrained()
{
    return m_eos.tryClaim(
        [this] {
            return streamEpoch();
        },
        [this] {
            return m_streamSamplesRead.load(std::memory_order_acquire);
        });
}

void StreamClock::noteUnderrun()
{
    m_underrunCount.fetch_add(1, std::memory_order_relaxed);
}

// --- Lock-free queries (any thread) ---

bool StreamClock::isQueueReady() const
{
    return m_gate.isOpen();
}

bool StreamClock::isSwitchArmed() const
{
    return m_gate.isArmed();
}

std::chrono::milliseconds StreamClock::positionOffset() const
{
    return std::chrono::milliseconds{m_positionOffset.load(std::memory_order_acquire)};
}

bool StreamClock::hasFormat(int sampleRate, int channels) const
{
    return m_format.matches(sampleRate, channels);
}

bool StreamClock::endOfStreamPending() const
{
    return m_eos.reached(
        [this] {
            return streamEpoch();
        },
        [this] {
            return m_streamSamplesRead.load(std::memory_order_acquire);
        });
}

bool StreamClock::endOfStreamArmed() const
{
    return m_eos.isArmed(streamEpoch());
}

qint64 StreamClock::trackSamplesRendered() const
{
    return m_trackSamplesRendered.load(std::memory_order_acquire);
}

// --- Quiesced only (audio callback stopped) ---

void StreamClock::resetPositionTracking()
{
    m_trackSamplesRendered.store(0, std::memory_order_release);
    m_positionOffset.store(0, std::memory_order_release);
}

void StreamClock::resetTrackSamplesRendered()
{
    m_trackSamplesRendered.store(0, std::memory_order_release);
}

void StreamClock::reset()
{
    // Clears EOS, boundaries, and position offset so a new stream can start,
    // while leaving the producer epoch and sample counters intact so
    // diagnostics still see the torn-down stream's final counts.
    m_boundaries.drain();
    m_eos.reset(streamEpoch());
    m_positionOffset.store(0, std::memory_order_release);
    m_formatChangePending.store(false, std::memory_order_relaxed);

    m_gate.reopen();
}

// --- Private helpers ---

void StreamClock::clampBudgetToFormatChange(std::uint64_t samplesRead, std::size_t &budget) const
{
    // Clamp the pre-read budget at the earliest upcoming format-change
    // boundary so we don't feed wrong-format samples into the device.
    // Same-format boundaries are not clamped (a short quantum would leave an
    // audible gap at track start), though a format change closely following
    // one may render through the end of the current quantum before stalling
    // on the next.
    for (std::size_t offset = 0;; ++offset) {
        const StreamBoundary *upcoming = m_boundaries.peekAt(offset);
        if (upcoming == nullptr) {
            break;
        }
        if (upcoming->epoch != streamEpoch() || samplesRead >= upcoming->streamSample) {
            continue; // stale entry, or already crossed
        }
        if (!hasFormat(upcoming->sampleRate, upcoming->channels)) {
            budget = std::min(budget, static_cast<std::size_t>(upcoming->streamSample - samplesRead));
            break;
        }
        // Same-format boundary: crossed mid-quantum, keep looking.
    }
}

void StreamClock::fireTrackBoundary(const StreamBoundary &boundary, qint64 initialTrackSamples)
{
    m_formatChangePending.store(false, std::memory_order_relaxed);
    m_positionOffset.store(0, std::memory_order_release);
    m_trackSamplesRendered.store(initialTrackSamples, std::memory_order_release);
    if (m_handlers.trackStarted) {
        m_handlers.trackStarted(boundary, initialTrackSamples);
    }
}
