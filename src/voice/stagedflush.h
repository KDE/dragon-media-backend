/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonsourceoptions.h"
#include "sink/producerstate.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

/**
 * Atomic one-shot slot for a staged flush command.
 *
 * Encapsulates a 64-bit atomic word containing:
 * - 1 bit pending flag (bit 63; zero word means no flush is pending)
 * - 20 bits epoch (bits 43..62)
 * - 16 bits fade-in duration in milliseconds (bits 27..42, 0..65535 ms)
 * - 1 bit hasReplayGain flag (bit 26; 0 = leave active gain unchanged)
 * - 26 bits replayGain (bits 0..25; top 26 bits of non-negative IEEE-754 float,
 *   rounded to nearest)
 */
class StagedFlush
{
public:
    struct Command {
        std::uint64_t epoch = 0;
        std::chrono::milliseconds fadeIn{0};
        std::optional<float> replayGain = std::nullopt;
    };

    void store(std::uint64_t epoch, std::chrono::milliseconds fadeIn, std::optional<float> replayGain = std::nullopt) noexcept
    {
        const auto clampedMs = std::clamp<std::int64_t>(fadeIn.count(), 0, static_cast<std::int64_t>(kFadeInMask));
        if (replayGain.has_value()) {
            m_word.store(pack(epoch, clampedMs, encodeReplayGainField(*replayGain)), std::memory_order_release);
            return;
        }

        // Preserve any unconsumed ReplayGain bits from an earlier pending flush
        // so a rapid same-track seek cannot clobber a promoted track's gain.
        std::uint64_t expected = m_word.load(std::memory_order_acquire);
        for (;;) {
            const std::uint64_t preservedRg = (expected != 0) ? (expected & kReplayGainFieldMask) : 0;
            const std::uint64_t desired = pack(epoch, clampedMs, preservedRg);
            if (m_word.compare_exchange_weak(expected, desired, std::memory_order_release, std::memory_order_acquire)) {
                break;
            }
        }
    }

    void updateReplayGainIfPending(float gain) noexcept
    {
        const std::uint64_t rgField = encodeReplayGainField(gain);
        std::uint64_t expected = m_word.load(std::memory_order_acquire);
        while (expected != 0) {
            const std::uint64_t desired = (expected & ~kReplayGainFieldMask) | rgField;
            if (m_word.compare_exchange_weak(expected, desired, std::memory_order_acq_rel, std::memory_order_acquire)) {
                return;
            }
        }
    }

    [[nodiscard]] std::optional<Command> take() noexcept
    {
        const auto word = m_word.exchange(0, std::memory_order_acq_rel);
        if (word == 0) {
            return std::nullopt;
        }
        return Command{
            .epoch = unpackEpoch(word),
            .fadeIn = unpackFadeIn(word),
            .replayGain = unpackReplayGain(word),
        };
    }

    void clear() noexcept
    {
        m_word.store(0, std::memory_order_release);
    }

    [[nodiscard]] bool isPending() const noexcept
    {
        return m_word.load(std::memory_order_acquire) != 0;
    }

private:
    static constexpr std::uint64_t kReplayGainBits = 26;
    static constexpr std::uint64_t kReplayGainMask = (std::uint64_t{1} << kReplayGainBits) - 1;
    static constexpr std::uint64_t kHasReplayGainBit = std::uint64_t{1} << kReplayGainBits;
    static constexpr std::uint64_t kReplayGainFieldMask = kHasReplayGainBit | kReplayGainMask;
    static constexpr std::uint64_t kFadeInShift = kReplayGainBits + 1;
    static constexpr std::uint64_t kFadeInBits = 16;
    static constexpr std::uint64_t kFadeInMask = (std::uint64_t{1} << kFadeInBits) - 1;
    static constexpr std::uint64_t kEpochShift = kFadeInShift + kFadeInBits;
    static constexpr std::uint64_t kEpochMask = ProducerState::kEpochMask;
    static constexpr std::uint64_t kPendingBit = std::uint64_t{1} << 63;

    static_assert(kEpochShift == 43);
    static_assert(DragonSourceOptions::MAX_CROSSFADE_DURATION.count() == static_cast<std::int64_t>(kFadeInMask));

    static std::uint64_t encodeReplayGainField(float gain) noexcept
    {
        const float safeGain = (std::isfinite(gain) && gain >= 0.0f) ? gain : 1.0f;
        std::uint32_t bits = std::bit_cast<std::uint32_t>(safeGain) & 0x7FFFFFFFu;
        // Round bits 30..5 to nearest without overflowing into IEEE-754 infinity.
        constexpr std::uint32_t kMaxRepresentable = 0x7F7FFFE0u;
        bits = (bits <= (kMaxRepresentable - 0x10u)) ? (bits + 0x10u) : kMaxRepresentable;
        return kHasReplayGainBit | (static_cast<std::uint64_t>(bits >> 5) & kReplayGainMask);
    }

    static constexpr std::uint64_t pack(std::uint64_t epoch, std::int64_t fadeInMs, std::uint64_t replayGainField) noexcept
    {
        return kPendingBit | ((epoch & kEpochMask) << kEpochShift) | ((static_cast<std::uint64_t>(fadeInMs) & kFadeInMask) << kFadeInShift)
            | (replayGainField & kReplayGainFieldMask);
    }

    static constexpr std::uint64_t unpackEpoch(std::uint64_t word) noexcept
    {
        return (word >> kEpochShift) & kEpochMask;
    }

    static constexpr std::chrono::milliseconds unpackFadeIn(std::uint64_t word) noexcept
    {
        return std::chrono::milliseconds{static_cast<std::int64_t>((word >> kFadeInShift) & kFadeInMask)};
    }

    static std::optional<float> unpackReplayGain(std::uint64_t word) noexcept
    {
        if ((word & kHasReplayGainBit) == 0) {
            return std::nullopt;
        }
        const auto bits = static_cast<std::uint32_t>(word & kReplayGainMask) << 5;
        return std::bit_cast<float>(bits);
    }

    std::atomic<std::uint64_t> m_word{0};
};
