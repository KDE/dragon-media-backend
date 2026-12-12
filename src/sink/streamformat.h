/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <atomic>
#include <cstdint>

/**
 * Thread-safe packed sample format (rate + channels) for one stream.
 *
 * Encapsulates a 64-bit atomic word containing:
 * - 32 bits sample rate (high bits)
 * - 32 bits channel count (low bits)
 *
 * One word so a format update is published atomically: a reader can never
 * observe a new rate paired with an old channel count.
 */
class StreamFormat
{
public:
    void store(int sampleRate, int channels) noexcept
    {
        m_word.store(pack(sampleRate, channels), std::memory_order_release);
    }

    [[nodiscard]] int sampleRate() const noexcept
    {
        return unpackRate(m_word.load(std::memory_order_acquire));
    }

    [[nodiscard]] int channels() const noexcept
    {
        return unpackChannels(m_word.load(std::memory_order_acquire));
    }

    [[nodiscard]] bool matches(int sampleRate, int channels) const noexcept
    {
        return m_word.load(std::memory_order_acquire) == pack(sampleRate, channels);
    }

private:
    static constexpr std::uint64_t pack(int sampleRate, int channels) noexcept
    {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(sampleRate)) << 32) | static_cast<std::uint32_t>(channels);
    }

    static constexpr int unpackRate(std::uint64_t word) noexcept
    {
        return static_cast<int>(static_cast<std::uint32_t>(word >> 32));
    }

    static constexpr int unpackChannels(std::uint64_t word) noexcept
    {
        return static_cast<int>(static_cast<std::uint32_t>(word));
    }

    std::atomic<std::uint64_t> m_word{0};
};