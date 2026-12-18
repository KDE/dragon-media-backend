/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "boundaryring.h"
#include "dragonmediabackend_private_export.h"
#include "endofstreammarker.h"
#include "producergate.h"
#include "producerstate.h"
#include "streamformat.h"

#include <QtGlobal>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

/**
 * Stream-progress state machine for one playback stream.
 *
 * Owns everything that answers "where is the stream?": the producer epoch and
 * sample counter, the boundary ring that drives track starts and format
 * stalls, the end-of-stream claim state, the sample/position counters, the
 * sample format, the producer gate, and the underrun counter. The sample-domain
 * work (fade envelopes, rendering) stays in the owning Voice, which consults
 * this clock from its render path.
 *
 * Two sample timelines:
 *  - Stream timeline (resets only on beginStream()): producerSamples() and
 *    streamSamplesRead(). Drives track boundaries and end-of-stream detection.
 *  - Track playback timeline (resets on every gapless track boundary, seek, or
 *    format reopen): trackSamplesRendered() and positionOffset(). Drives UI
 *    playback position.
 *
 * Threading contract (methods below are grouped by owning thread):
 *  - Decode thread (producer): writes samples/boundaries/EOS tagged with epoch.
 *  - Qt main thread: stages switches (reserveEpoch, armSwitch, closeGate,
 *    reopenIfIdle), updates format/position offset, and takes drained emission.
 *  - Audio callback thread: publishes staged streams (beginStream), advances
 *    boundaries, records read/rendered samples, and claims drained EOS.
 *  - Quiesced only: resets called when the audio callback is stopped.
 */
class DRAGONMEDIABACKEND_TESTS_EXPORT StreamClock
{
public:
    using StreamBoundary = ::StreamBoundary;

    // Invoked on the audio thread
    struct EventHandlers {
        std::function<void(const StreamBoundary &boundary, qint64 initialTrackSamples)> trackStarted;
        std::function<void(int sampleRate, int channels, std::uint64_t epoch)> formatChangeRequired;
    };

    StreamClock();
    ~StreamClock();

    StreamClock(const StreamClock &) = delete;
    StreamClock &operator=(const StreamClock &) = delete;
    StreamClock(StreamClock &&) = delete;
    StreamClock &operator=(StreamClock &&) = delete;

    void setEventHandlers(EventHandlers handlers);

    // --- Decode thread (producer) ---

    // Record a track/format boundary between two sample chunks. Returns false
    // when the boundary ring is full (logged; boundaries are rare and always
    // drained by the callback). epochTag must be the epoch the producer
    // observed before the write/promotion this boundary belongs to.
    bool boundaryTrackStart(std::uint32_t trackId,
                            int sampleRate,
                            int channels,
                            std::optional<std::chrono::milliseconds> duration,
                            std::uint64_t epochTag,
                            float replayGain = 1.0f);

    // Arm the end-of-stream marker for the stream identified by epochTag.
    bool boundaryEndOfStream(std::uint64_t epochTag);

    // Retract a pending (unclaimed) EOS marker (e.g. when a gapless next track arrives).
    bool retractEndOfStream();

    // Advance the stream-timeline producer sample counter for epochTag.
    void samplesProduced(std::uint64_t epochTag, std::size_t count);

    // --- Main thread (staging, format & control) ---

    // Atomically bump the epoch and return the new value. Called once per
    // staged stream switch; beginStream() publishes the stream under it.
    [[nodiscard]] std::uint64_t reserveEpoch();

    // Gate producers because a switch request is about to be staged.
    // Transitions Open or Closed -> SwitchArmed (no-op if already SwitchArmed).
    void armSwitch();
    void closeGate();
    bool reopenIfIdle();

    // Stage the seek position offset (reported until the audio callback
    // crosses a new track boundary or resets tracking).
    void setPositionOffset(std::chrono::milliseconds offset);

    void setFormat(int sampleRate, int channels);

    // Finalize a queued drained() emission on the main thread (Claimed -> Emitted).
    [[nodiscard]] bool takeDrainedEmission();

    // --- Audio callback thread ---

    // Publish a new stream under the epoch minted at staging time and reopen the gate.
    void beginStream(std::uint64_t epoch);

    // Pre-read boundary check: discards stale-epoch boundaries, fires any
    // already-reached same-format boundaries, and clamps `budget` at the
    // earliest upcoming format-change boundary. Returns false if stalled at a
    // format-change boundary (firing formatChangeRequired once while stalled).
    [[nodiscard]] bool prepareReadBudget(std::size_t &budget);

    // Post-read boundary check: discards stale-epoch boundaries and fires any
    // same-format boundaries crossed by the read, rewinding trackSamplesRendered()
    // to the overshoot past the boundary. Returns true if a boundary was crossed.
    bool advanceBoundariesAfterRead();

    // Stream timeline: samples pulled from the pipe in this stream epoch.
    void noteSamplesRead(std::size_t count);

    // Track playback timeline: samples rendered in the current track.
    void noteSamplesRendered(std::size_t count);

    // Claim a reached EOS marker (Pending -> Claimed) so drain can begin.
    [[nodiscard]] bool tryClaimDrained();

    // Count one starvation quantum; the owning Voice decides when silence is an underrun.
    void noteUnderrun();

    // --- Lock-free queries (any thread) ---

    [[nodiscard]] std::uint64_t streamEpoch() const
    {
        return m_producerState.epoch();
    }
    [[nodiscard]] bool isQueueReady() const;
    [[nodiscard]] bool isSwitchArmed() const;

    [[nodiscard]] std::chrono::milliseconds positionOffset() const;

    [[nodiscard]] bool hasFormat(int sampleRate, int channels) const;
    [[nodiscard]] int currentSampleRate() const
    {
        return m_format.sampleRate();
    }
    [[nodiscard]] int currentChannels() const
    {
        return m_format.channels();
    }

    [[nodiscard]] bool endOfStreamPending() const;
    [[nodiscard]] bool endOfStreamArmed() const;

    // Stream timeline counters
    [[nodiscard]] qint64 producerSamples() const
    {
        return static_cast<qint64>(m_producerState.samples());
    }
    [[nodiscard]] qint64 streamSamplesRead() const
    {
        return static_cast<qint64>(m_streamSamplesRead.load(std::memory_order_acquire));
    }

    // Track playback timeline counter
    [[nodiscard]] qint64 trackSamplesRendered() const;

    [[nodiscard]] int underrunCount() const
    {
        return m_underrunCount.load(std::memory_order_relaxed);
    }

    // --- Quiesced only (audio callback stopped) ---

    void resetPositionTracking();
    // Zero the track playback counter only; part of quiesced voice resets.
    void resetTrackSamplesRendered();

    // Full teardown: drains the boundary ring, clears EOS state, position
    // offset, and format-stall flag, and reopens the gate while preserving
    // epoch and sample counters for diagnostics.
    void reset();

private:
    void clampBudgetToFormatChange(std::uint64_t samplesRead, std::size_t &budget) const;
    void fireTrackBoundary(const StreamBoundary &boundary, qint64 initialTrackSamples);

    EventHandlers m_handlers;

    // Producer side (decode thread)
    alignas(64) BoundaryRing m_boundaries;
    ProducerState m_producerState{1};

    // Audio callback side (audio thread)
    alignas(64) std::atomic<std::uint64_t> m_streamSamplesRead{0};
    std::atomic<qint64> m_trackSamplesRendered{0};

    // Main-thread staging side
    alignas(64) std::atomic<std::chrono::milliseconds::rep> m_positionOffset{0};
    StreamFormat m_format;
    ProducerGate m_gate;

    alignas(64) EndOfStreamMarker m_eos{1};
    std::atomic<bool> m_formatChangePending{false};
    std::atomic<int> m_underrunCount{0};
};
