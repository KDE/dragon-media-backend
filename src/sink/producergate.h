/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <atomic>
#include <cstdint>

/**
 * Thread-safe producer gate for one playback stream.
 *
 * State transitions:
 *   Open --arm()--> SwitchArmed --publish()--> Open
 *    | ^                 ^
 *    | | close() /       | arm()
 *    v | reopenIfIdle()  |
 *   Closed --------------+
 *
 * close() and publish() return the previous state so the caller can log
 * unexpected transitions; the gate itself stays logging-free.
 */
class ProducerGate
{
public:
    enum class State : std::uint8_t {
        Open, // producers may write; counted
        SwitchArmed, // a stream-switch request is staged; the audio thread publishes it
        Closed, // gate held closed with no pending audio-thread action (hard hold / teardown)
    };

    void arm() noexcept
    {
        m_state.store(State::SwitchArmed, std::memory_order_release);
    }

    State close() noexcept
    {
        return m_state.exchange(State::Closed, std::memory_order_acq_rel);
    }

    bool reopenIfIdle() noexcept
    {
        State expected = State::Closed;
        return m_state.compare_exchange_strong(expected, State::Open, std::memory_order_acq_rel, std::memory_order_acquire);
    }

    // CAS SwitchArmed -> Open; returns the previous state (Open means a
    // concurrent cancel already reopened the gate).
    State publish() noexcept
    {
        State expected = State::SwitchArmed;
        m_state.compare_exchange_strong(expected, State::Open, std::memory_order_acq_rel, std::memory_order_acquire);
        return expected;
    }

    void reopen() noexcept
    {
        m_state.store(State::Open, std::memory_order_release);
    }

    [[nodiscard]] bool isOpen() const noexcept
    {
        return m_state.load(std::memory_order_acquire) == State::Open;
    }

    [[nodiscard]] bool isArmed() const noexcept
    {
        return m_state.load(std::memory_order_acquire) == State::SwitchArmed;
    }

private:
    std::atomic<State> m_state{State::Open};
};