/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonsourceoptions.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>

/**
 * Atomic single-word slot for a staged fade-out command.
 *
 * Encapsulates a 64-bit atomic word as the single source of truth for
 * voice fade-out state (crossfade, stop-fade, and pause-fade):
 * - Bits 0..31:  std::uint32_t token (monotonically incremented on each publish)
 * - Bits 32..47: std::uint16_t durationMs (0..65535 ms)
 * - Bits 48..49: Action (None = 0, FadeOut = 1, Cancel = 2)
 * - Bit 50:      bool incomingHasFadeIn (for crossfade slow-load hold)
 */
class StagedFadeOut
{
public:
    enum class Action : std::uint8_t {
        None = 0,
        FadeOut = 1,
        Cancel = 2,
    };

    struct Command {
        std::uint32_t token = 0;
        std::chrono::milliseconds duration{0};
        Action action = Action::None;
        bool incomingHasFadeIn = false;
    };

    std::uint32_t publishFadeOut(std::chrono::milliseconds duration, bool incomingHasFadeIn) noexcept
    {
        const auto clampedMs = static_cast<std::uint16_t>(std::clamp<std::int64_t>(duration.count(), 0, static_cast<std::int64_t>(kDurationMask)));
        std::uint64_t expected = m_word.load(std::memory_order_acquire);
        for (;;) {
            const std::uint32_t nextToken = bumpToken(unpackToken(expected));
            const std::uint64_t desired = pack(nextToken, clampedMs, Action::FadeOut, incomingHasFadeIn);
            if (m_word.compare_exchange_weak(expected, desired, std::memory_order_acq_rel, std::memory_order_acquire)) {
                return nextToken;
            }
        }
    }

    std::uint32_t publishCancel() noexcept
    {
        std::uint64_t expected = m_word.load(std::memory_order_acquire);
        for (;;) {
            const std::uint32_t nextToken = bumpToken(unpackToken(expected));
            const std::uint64_t desired = pack(nextToken, 0, Action::Cancel, false);
            if (m_word.compare_exchange_weak(expected, desired, std::memory_order_acq_rel, std::memory_order_acquire)) {
                return nextToken;
            }
        }
    }

    [[nodiscard]] bool isPauseFadePending() const noexcept
    {
        return unpackAction(m_word.load(std::memory_order_acquire)) == Action::FadeOut;
    }

    [[nodiscard]] bool tryFinishPauseFade(std::uint32_t token) noexcept
    {
        std::uint64_t expected = m_word.load(std::memory_order_acquire);
        for (;;) {
            if (unpackAction(expected) != Action::FadeOut || unpackToken(expected) != token) {
                return false;
            }
            const std::uint64_t desired = pack(token, 0, Action::None, false);
            if (m_word.compare_exchange_weak(expected, desired, std::memory_order_acq_rel, std::memory_order_acquire)) {
                return true;
            }
        }
    }

    [[nodiscard]] Command load() const noexcept
    {
        const std::uint64_t word = m_word.load(std::memory_order_acquire);
        return Command{
            .token = unpackToken(word),
            .duration = std::chrono::milliseconds{static_cast<std::int64_t>(unpackDurationMs(word))},
            .action = unpackAction(word),
            .incomingHasFadeIn = unpackIncomingHasFadeIn(word),
        };
    }

private:
    static constexpr std::uint64_t kTokenMask = 0xFFFFFFFFull;
    static constexpr std::uint64_t kDurationShift = 32;
    static constexpr std::uint64_t kDurationBits = 16;
    static constexpr std::uint64_t kDurationMask = (std::uint64_t{1} << kDurationBits) - 1;
    static constexpr std::uint64_t kActionShift = kDurationShift + kDurationBits;
    static constexpr std::uint64_t kActionMask = 0x3ull;
    static constexpr std::uint64_t kIncomingHasFadeInBit = std::uint64_t{1} << (kActionShift + 2);

    static_assert(kActionShift == 48);
    static_assert(kIncomingHasFadeInBit == (std::uint64_t{1} << 50));
    static_assert(DragonSourceOptions::MAX_CROSSFADE_DURATION.count() == static_cast<std::int64_t>(kDurationMask));

    static constexpr std::uint32_t bumpToken(std::uint32_t current) noexcept
    {
        const std::uint32_t next = current + 1u;
        return next == 0u ? 1u : next;
    }

    static constexpr std::uint64_t pack(std::uint32_t token, std::uint16_t durationMs, Action action, bool incomingHasFadeIn) noexcept
    {
        return static_cast<std::uint64_t>(token) | (static_cast<std::uint64_t>(durationMs) << kDurationShift)
            | ((static_cast<std::uint64_t>(action) & kActionMask) << kActionShift) | (incomingHasFadeIn ? kIncomingHasFadeInBit : 0ull);
    }

    static constexpr std::uint32_t unpackToken(std::uint64_t word) noexcept
    {
        return static_cast<std::uint32_t>(word & kTokenMask);
    }

    static constexpr std::uint16_t unpackDurationMs(std::uint64_t word) noexcept
    {
        return static_cast<std::uint16_t>((word >> kDurationShift) & kDurationMask);
    }

    static constexpr Action unpackAction(std::uint64_t word) noexcept
    {
        return static_cast<Action>((word >> kActionShift) & kActionMask);
    }

    static constexpr bool unpackIncomingHasFadeIn(std::uint64_t word) noexcept
    {
        return (word & kIncomingHasFadeInBit) != 0;
    }

    std::atomic<std::uint64_t> m_word{0};
};
