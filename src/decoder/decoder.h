/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "completion.h"
#include "cppcompat.h"
#include "dragonmediabackend_private_export.h"
#include "player/event.h"

#include <QObject>
#include <QString>

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

class DRAGONMEDIABACKEND_TESTS_EXPORT Decoder : public QObject
{
    Q_OBJECT

public:
    using ReadCallback = compat::move_only_function<int(std::span<uint8_t>)>;

    enum class SeekWhence {
        Set,
        Cur,
        End
    };

    using SeekCallback = std::function<qint64(qint64 offset, SeekWhence whence)>;
    using SizeCallback = std::function<qint64()>;

    explicit Decoder(ReadCallback readCb,
                     SeekCallback seekCb = nullptr,
                     SizeCallback sizeCb = nullptr,
                     const QString &filePath = {},
                     QObject *parent = nullptr);
    ~Decoder() override;

    Decoder(const Decoder &) = delete;
    Decoder &operator=(const Decoder &) = delete;
    Decoder(Decoder &&) = delete;
    Decoder &operator=(Decoder &&) = delete;

    DragonMediaBackend::InitResult initialize();

    compat::generator<DragonMediaBackend::DecodeEvent> decodeLoop(std::stop_token st);

    void requestSeek(std::chrono::milliseconds position);
    [[nodiscard]] bool hasPendingSeek() const noexcept
    {
        return m_seekRequested.load(std::memory_order_acquire);
    }

    bool hasFatalError() const;

Q_SIGNALS:

    void streamError(const QString &message);

private:
    ReadCallback m_networkCallback;
    SeekCallback m_seekCallback;
    SizeCallback m_sizeCallback;
    QString m_filePath;

    std::atomic<bool> m_seekRequested{false};
    std::atomic<std::chrono::milliseconds::rep> m_seekTarget{0};

    struct DecodeSession;
    std::unique_ptr<DecodeSession> m_session;

    bool initializeAvio(DecodeSession &session);
    std::expected<void, QString> openContainer(DecodeSession &session);
    bool findAudioStream(DecodeSession &session);
    bool setupCodec(DecodeSession &session);
    bool setupResampler(DecodeSession &session);
    bool allocatePacketAndFrame(DecodeSession &session);
    bool readAndProcessPacket(DecodeSession &session);

    bool isRecoverableReadError(int errorCode) const;

    QString avErrorString(int errorCode) const;

    std::optional<DragonMediaBackend::SamplesChunk> drainDecoderFrames(DecodeSession &session);
    void flushDecoder(DecodeSession &session);
    std::optional<DragonMediaBackend::SamplesChunk> flushResampler(DecodeSession &session);

    // Resamples up to maxOutSamples from the given input (nullptr to drain the
    // resampler) into a pooled buffer and wraps it in a self-owning chunk.
    std::optional<DragonMediaBackend::SamplesChunk> resampleInto(DecodeSession &session, const uint8_t *const *in, int inSamples, int maxOutSamples);

    std::atomic<bool> m_hadFatalError{false};
};
