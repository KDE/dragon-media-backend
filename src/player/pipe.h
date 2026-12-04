/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_private_export.h"

#include <LockFreeSpscQueue.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <span>
#include <stop_token>
#include <thread>
#include <vector>

template<typename T>
class DRAGONMEDIABACKEND_TESTS_EXPORT Pipe
{
public:
    static constexpr size_t kDefaultCapacity = 65536;

    class DRAGONMEDIABACKEND_TESTS_EXPORT Producer
    {
    public:
        Producer() = default;

        size_t write(std::span<const T> items, const std::stop_token &st);

        // Writes items, but discards the unwritten remainder as soon as
        // shouldAbort() returns true. Used so a producer parked on a full
        // pipe can abandon stale content without waiting for a consumer.
        size_t write(std::span<const T> items, const std::stop_token &st, const std::function<bool()> &shouldAbort);

        template<typename Func>
        size_t writeSomeWith(size_t maxItems, Func &&fn);
        void notify();

        size_t available() const;

    private:
        friend class Pipe;
        explicit Producer(Pipe *pipe)
            : m_pipe(pipe)
        {
        }
        Pipe *m_pipe = nullptr;
    };

    class DRAGONMEDIABACKEND_TESTS_EXPORT Consumer
    {
    public:
        Consumer() = default;

        bool waitFor(size_t minItems, const std::stop_token &st);

        template<typename Func>
        size_t readSomeWith(size_t maxItems, Func &&fn);

        void drain();

        size_t ready() const;

    private:
        friend class Pipe;
        explicit Consumer(Pipe *pipe)
            : m_pipe(pipe)
        {
        }
        Pipe *m_pipe = nullptr;
    };

    explicit Pipe(size_t capacity = kDefaultCapacity);

    Producer producer()
    {
        return Producer(this);
    }
    Consumer consumer()
    {
        return Consumer(this);
    }

    void setProducerDone(bool done) noexcept
    {
        m_producerDone.store(done, std::memory_order_release);
    }

    [[nodiscard]] bool producerDone() const noexcept
    {
        return m_producerDone.load(std::memory_order_acquire);
    }

private:
    std::vector<T> m_buffer;
    LockFreeSpscQueue<T> m_queue;
    std::condition_variable_any m_consumer_cv;
    std::condition_variable_any m_producer_cv;
    std::mutex m_cvMutex;
    std::atomic<bool> m_producerDone{false};
};

template<typename T>
template<typename Func>
size_t Pipe<T>::Producer::writeSomeWith(size_t maxItems, Func &&fn)
{
    size_t n = m_pipe->m_queue.try_write(maxItems, std::forward<Func>(fn));
    if (n > 0) {
        m_pipe->m_consumer_cv.notify_one();
    }
    return n;
}

template<typename T>
template<typename Func>
size_t Pipe<T>::Consumer::readSomeWith(size_t maxItems, Func &&fn)
{
    size_t n = m_pipe->m_queue.try_read(maxItems, std::forward<Func>(fn));
    if (n > 0) {
        m_pipe->m_producer_cv.notify_one();
    }
    return n;
}
