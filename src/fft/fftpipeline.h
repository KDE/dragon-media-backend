/**
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <dragonfftframe.h>
#include <dragonspectrumanalyzer.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <thread>
#include <vector>

template<typename T>
class Pipe;
struct PcmBlock;
class FftProcessor;

class FftPipeline
{
public:
    explicit FftPipeline(Pipe<PcmBlock> *pipe);
    ~FftPipeline();

    FftPipeline(const FftPipeline &) = delete;
    FftPipeline &operator=(const FftPipeline &) = delete;
    FftPipeline(FftPipeline &&) = delete;
    FftPipeline &operator=(FftPipeline &&) = delete;

    void setMode(DragonSpectrumAnalyzer::Mode mode);
    void setChannelMode(DragonSpectrumAnalyzer::ChannelMode channelMode);
    void setFftRate(int rate);
    [[nodiscard]] DragonSpectrumAnalyzer::Mode mode() const;
    [[nodiscard]] DragonSpectrumAnalyzer::ChannelMode channelMode() const;

    void stop();

    void restart();

    using FrameCallback = std::function<void(DragonFftFrame)>;
    void setFrameCallback(FrameCallback cb);

private:
    static constexpr size_t kBufferCapacity = 65536;

    void ensureInfrastructure();
    void teardown();
    void startThread();
    void stopThread();
    void restartThread();

    std::unique_ptr<FftProcessor> m_fftProcessor;

    std::jthread m_fftThread;

    Pipe<PcmBlock> *const m_fftPipe;

    DragonSpectrumAnalyzer::Mode m_currentMode = DragonSpectrumAnalyzer::Mode::Off;
    DragonSpectrumAnalyzer::ChannelMode m_channelMode = DragonSpectrumAnalyzer::ChannelMode::Mono;
    int m_fftRate = 60;
    bool m_infrastructureCreated = false;

    FrameCallback m_frameCallback;
};
