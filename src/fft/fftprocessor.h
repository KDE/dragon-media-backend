/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "cppcompat.h"
#include <dragonfftframe.h>
#include <dragonspectrumanalyzer.h>

#include <array>
#include <atomic>
#include <complex>
#include <functional>
#include <memory>
#include <span>
#include <stop_token>

#include "pcmblock.h"
#include "player/pipe.h"

template<typename T>
class kissfft;

class FftProcessor
{
public:
    static constexpr size_t FFT_SIZE = 4096;
    static constexpr float MIN_FREQ = 40.0f;
    static constexpr float MAX_FREQ = 16000.0f;
    static constexpr int NUM_LOG_BINS = DragonFftFrame::NUM_FREQUENCIES;
    static constexpr int NUM_BAR_BINS = DragonFftFrame::NUM_BARS;

    using FrameCallback = compat::move_only_function<void(DragonFftFrame)>;

    FftProcessor();
    ~FftProcessor();

    FftProcessor(const FftProcessor &) = delete;
    FftProcessor &operator=(const FftProcessor &) = delete;
    FftProcessor(FftProcessor &&) = delete;
    FftProcessor &operator=(FftProcessor &&) = delete;

    void setConsumer(Pipe<PcmBlock>::Consumer consumer);

    using FftMode = DragonSpectrumAnalyzer::Mode;
    using ChannelMode = DragonSpectrumAnalyzer::ChannelMode;

    void setFftMode(FftMode mode);
    void setChannelMode(ChannelMode channelMode);
    void setFftRate(int rate);

    void setFrameCallback(FrameCallback cb);

    void processLoop(const std::stop_token &st);

    void reset();

    static void applyHannWindow(std::span<float> data);

private:
    static constexpr size_t HISTORY_SIZE = FFT_SIZE * 2;
    static constexpr size_t MAX_ANALYSIS_CHANNELS = 2;
    static constexpr float SILENCE_DB = -80.0f;

    struct MelBinSpec {
        int startBin = 0;
        int endBin = 0;
        float frac = 0.0f;
        bool interpolate = false;
    };

    Pipe<PcmBlock>::Consumer m_consumer;

    // Active input format, carried in-band on every PcmBlock; FFT-thread
    // confined (drainPipeToHistory is the only writer and the loop the only
    // reader). 0 = unknown until the first valid block arrives.
    int m_sampleRate = 0;
    int m_channelCount = 0;
    int m_cachedSampleRate = 0;

    std::atomic<FftMode> m_fftMode{FftMode::Off};
    std::atomic<ChannelMode> m_channelMode{ChannelMode::Mono};
    std::atomic<int> m_fftRate{60};

    std::unique_ptr<kissfft<float>> m_fft;
    std::array<float, FFT_SIZE> m_inputWindow;
    std::array<std::array<float, NUM_BAR_BINS>, MAX_ANALYSIS_CHANNELS> m_prevBars{};
    std::array<float, FFT_SIZE / 2> m_binScale{};
    std::array<MelBinSpec, NUM_LOG_BINS> m_detailedBinSpecs{};
    std::array<MelBinSpec, NUM_BAR_BINS> m_barBinSpecs{};

    void transformReal(std::span<const float, FFT_SIZE> input, std::span<std::complex<float>, FFT_SIZE / 2> output);

    bool drainPipeToHistory(const std::stop_token &st);
    void resetFormatHistory();
    void resetBarDecay();
    void ensureFormatCache(int sampleRate);
    void readMonoMixWindowEndingAt(size_t endPos, std::span<float, FFT_SIZE> out) const;
    void readChannelWindowEndingAt(size_t endPos, size_t channel, std::span<float, FFT_SIZE> out) const;
    bool historyHasEnoughForWindow() const;

    [[nodiscard]] float getMagnitude(std::span<const std::complex<float>, FFT_SIZE / 2> fftOut, int idx) const;
    [[nodiscard]] float evalMelBin(std::span<const std::complex<float>, FFT_SIZE / 2> fftOut, MelBinSpec spec) const;

    void fillDetailedBins(std::span<float> frequenciesDb, std::span<const std::complex<float>, FFT_SIZE / 2> fftOut) const;

    void fillBarBins(std::span<float> barData,
                     std::span<const std::complex<float>, FFT_SIZE / 2> fftOut,
                     float decayRate,
                     std::array<float, NUM_BAR_BINS> &prevBars);

    [[nodiscard]] DragonFftChannel computeChannel(std::span<float, FFT_SIZE> window, FftMode mode, float decayRate, std::array<float, NUM_BAR_BINS> &prevBars);

    void emitFrame(const DragonFftFrame &frame);

    FrameCallback m_frameCallback;

    std::array<std::array<float, HISTORY_SIZE>, MAX_ANALYSIS_CHANNELS> m_history{};
    size_t m_historyWritePos = 0;
    size_t m_historyTotalSamples = 0;
    size_t m_lastFrameAtSample = 0;

    std::chrono::microseconds m_newestBlockPts{};
};