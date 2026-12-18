/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

struct StreamBoundary {
    std::uint64_t epoch = 0; // stream epoch the entry was recorded in
    std::uint64_t streamSample = 0; // absolute stream sample index the boundary applies after
    std::uint32_t trackId = 0;
    int sampleRate = 0;
    int channels = 0;
    std::optional<std::chrono::milliseconds> duration = std::nullopt;
    float replayGain = 1.0f;
};

/**
 * Bounded MPSC ring buffer for StreamBoundary entries.
 *
 * Producers (decode thread) serialize via a mutex on push(); the single
 * consumer (audio callback thread) reads lock-free via peek()/peekAt()/pop()
 * and drain().
 */
class BoundaryRing
{
public:
    static constexpr std::size_t kCapacity = 8;

    bool push(const StreamBoundary &boundary)
    {
        std::scoped_lock lock(m_pushMutex);
        const auto head = m_head.load(std::memory_order_relaxed);
        const auto tail = m_tail.load(std::memory_order_acquire);
        if (head - tail >= kCapacity) {
            return false;
        }
        m_storage[head & kMask] = boundary;
        m_head.store(head + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] const StreamBoundary *peek() const
    {
        return peekAt(0);
    }

    // The boundary `offset` entries ahead of the tail (0 == peek()).
    // Consumer-thread only.
    [[nodiscard]] const StreamBoundary *peekAt(std::size_t offset) const
    {
        const auto tail = m_tail.load(std::memory_order_relaxed);
        if (m_head.load(std::memory_order_acquire) - tail <= offset) {
            return nullptr;
        }
        return &m_storage[(tail + offset) & kMask];
    }

    void pop()
    {
        m_tail.fetch_add(1, std::memory_order_release);
    }

    void drain()
    {
        while (peek() != nullptr) {
            pop();
        }
    }

private:
    static constexpr std::size_t kMask = kCapacity - 1;

    std::mutex m_pushMutex;
    std::array<StreamBoundary, kCapacity> m_storage{};
    std::atomic<std::uint64_t> m_head{0};
    std::atomic<std::uint64_t> m_tail{0};
};
