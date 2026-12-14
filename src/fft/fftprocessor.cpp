/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <fftprocessor.h>

#include <kissfft.hh>

#include "dragonmediabackend_fft_logging.h"

#include "cppcompat.h"
#include "player/pipe.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <complex>
#include <numbers>
#include <ranges>
#include <thread>

namespace
{
#if !defined(_MSC_VER) || defined(__cpp_lib_constexpr_cmath)
#define DRAGON_CONSTEXPR_MATH constexpr
#else
#define DRAGON_CONSTEXPR_MATH inline
#endif

DRAGON_CONSTEXPR_MATH float hzToMel(float f)
{
    return 2595.0f * std::log10(1.0f + f / 700.0f);
}

DRAGON_CONSTEXPR_MATH float melToHz(float m)
{
    return 700.0f * (std::pow(10.0f, m / 2595.0f) - 1.0f);
}
#undef DRAGON_CONSTEXPR_MATH
}

using namespace std::chrono_literals;

FftProcessor::FftProcessor()
    : m_fft(std::make_unique<kissfft<float>>(FFT_SIZE / 2, false))
    , m_inputWindow{}
{
    resetBarDecay();
}

FftProcessor::~FftProcessor() = default;

void FftProcessor::setConsumer(Pipe<PcmBlock>::Consumer consumer)
{
    m_consumer = std::move(consumer);
}

void FftProcessor::setFftMode(FftMode mode)
{
    m_fftMode.store(mode, std::memory_order_relaxed);
}

void FftProcessor::setChannelMode(ChannelMode channelMode)
{
    m_channelMode.store(channelMode, std::memory_order_relaxed);
}

void FftProcessor::setFftRate(int rate)
{
    m_fftRate.store(rate, std::memory_order_relaxed);
}

void FftProcessor::resetBarDecay()
{
    for (auto &bars : m_prevBars) {
        bars.fill(SILENCE_DB);
    }
}

void FftProcessor::reset()
{
    resetBarDecay();
    for (auto &history : m_history) {
        history.fill(0.0f);
    }
    m_historyWritePos = 0;
    m_historyTotalSamples = 0;
    m_lastFrameAtSample = 0;
    m_newestBlockPts = {};
    // Unknown again: the first valid block of the next stream re-establishes
    // the in-band format.
    m_sampleRate = 0;
    m_channelCount = 0;
    m_cachedSampleRate = 0;
}

void FftProcessor::transformReal(std::span<const float, FFT_SIZE> input, std::span<std::complex<float>, FFT_SIZE / 2> output)
{
    m_fft->transform_real(input.data(), output.data());
}

void FftProcessor::setFrameCallback(FrameCallback cb)
{
    m_frameCallback = std::move(cb);
}

void FftProcessor::processLoop(const std::stop_token &st)
{
    auto prevMode = FftMode::Off;
    auto prevChannelMode = m_channelMode.load(std::memory_order_relaxed);
    bool primed = false;

    while (!st.stop_requested()) {
        const FftMode mode = m_fftMode.load(std::memory_order_relaxed);
        const ChannelMode channelMode = m_channelMode.load(std::memory_order_relaxed);

        if (mode == FftMode::Off) {
            prevMode = FftMode::Off;
            prevChannelMode = channelMode;
            primed = false;
            drainPipeToHistory(st);
            m_consumer.waitFor(1, st);
            continue;
        }

        if (prevMode == FftMode::Off && (mode == FftMode::BarsOnly || mode == FftMode::Both)) {
            resetBarDecay();
        } else if (prevChannelMode != channelMode) {
            if (channelMode == ChannelMode::Stereo) {
                m_prevBars[1] = m_prevBars[0];
            } else if (m_channelCount != 1) {
                std::ranges::transform(m_prevBars[0], m_prevBars[1], m_prevBars[0].begin(), [](float l, float r) {
                    return std::max(l, r);
                });
            }
        }
        prevMode = mode;
        prevChannelMode = channelMode;

        const int sr = m_sampleRate;
        if (sr <= 0) {
            // Format not yet known: no block with valid metadata has
            // arrived; just keep draining.
            std::ignore = drainPipeToHistory(st);
            m_consumer.waitFor(1, st);
            continue;
        }
        const int actualRate = std::max(1, m_fftRate.load(std::memory_order_relaxed));
        const size_t hopSamples = static_cast<size_t>(sr) / static_cast<size_t>(actualRate);
        const bool blockMode = hopSamples >= FFT_SIZE;
        const size_t step = blockMode ? FFT_SIZE : hopSamples;
        const size_t prime = blockMode ? 0 : FFT_SIZE - hopSamples;
        const float effectiveRate = static_cast<float>(sr) / static_cast<float>(step);
        const float decayRate = 1.5f * (60.0f / effectiveRate);

        bool gotData = drainPipeToHistory(st);

        if (!primed) {
            if (historyHasEnoughForWindow()) {
                primed = true;
                m_lastFrameAtSample = prime;
            } else {
                if (!gotData && !st.stop_requested())
                    m_consumer.waitFor(1, st);
                continue;
            }
        }

        while (m_historyTotalSamples >= (m_lastFrameAtSample + step) && !st.stop_requested()) {
            const size_t endPos = m_lastFrameAtSample + step - 1;
            if (channelMode == ChannelMode::Mono) {
                if (m_channelCount == 1) {
                    readChannelWindowEndingAt(endPos, 0, m_inputWindow);
                } else {
                    readMonoMixWindowEndingAt(endPos, m_inputWindow);
                }
                emitFrame(DragonFftFrame(computeChannel(m_inputWindow, mode, decayRate, m_prevBars[0]), m_newestBlockPts));
            } else if (m_channelCount == 1) {
                readChannelWindowEndingAt(endPos, 0, m_inputWindow);
                DragonFftChannel ch = computeChannel(m_inputWindow, mode, decayRate, m_prevBars[0]);
                emitFrame(DragonFftFrame(ch, ch, m_newestBlockPts));
            } else {
                std::array<DragonFftChannel, MAX_ANALYSIS_CHANNELS> channels;
                for (size_t c = 0; c < MAX_ANALYSIS_CHANNELS; ++c) {
                    readChannelWindowEndingAt(endPos, c, m_inputWindow);
                    channels[c] = computeChannel(m_inputWindow, mode, decayRate, m_prevBars[c]);
                }
                emitFrame(DragonFftFrame(std::move(channels[0]), std::move(channels[1]), m_newestBlockPts));
            }

            m_lastFrameAtSample += step;
        }

        if (!gotData && !st.stop_requested()) {
            m_consumer.waitFor(1, st);
        }
    }
}

bool FftProcessor::drainPipeToHistory(const std::stop_token &st)
{
    bool gotAny = false;

    while (m_consumer.ready() && !st.stop_requested()) {
        m_consumer.readSomeWith(m_consumer.ready(), [&](std::span<const PcmBlock> b1, std::span<const PcmBlock> b2) {
            auto processBlock = [&](const PcmBlock &blk) {
                if (blk.sampleRate <= 0 || blk.channels <= 0) {
                    qCWarning(dragonMediaBackendFft) << "ignoring PcmBlock without valid format metadata";
                    return;
                }
                if (blk.sampleRate != m_sampleRate || blk.channels != m_channelCount) {
                    // In-band format switch: no samples consumed under the
                    // previous channel count are valid against the new one.
                    resetFormatHistory();
                    m_sampleRate = blk.sampleRate;
                    m_channelCount = blk.channels;
                    ensureFormatCache(m_sampleRate);
                }

                m_newestBlockPts = blk.pts;

                const int ch = m_channelCount;
                for (size_t i = 0; i + ch <= blk.count; i += ch) {
                    if (ch == 1) {
                        m_history[0][m_historyWritePos] = blk.samples[i];
                    } else if (ch == 2) {
                        m_history[0][m_historyWritePos] = blk.samples[i];
                        m_history[1][m_historyWritePos] = blk.samples[i + 1];
                    } else {
                        float leftSum = 0.0f;
                        float rightSum = 0.0f;
                        int leftCount = 0;
                        int rightCount = 0;
                        for (int c = 0; c < ch; ++c) {
                            if (c % 2 == 0) {
                                leftSum += blk.samples[i + c];
                                ++leftCount;
                            } else {
                                rightSum += blk.samples[i + c];
                                ++rightCount;
                            }
                        }
                        m_history[0][m_historyWritePos] = leftSum / static_cast<float>(leftCount);
                        m_history[1][m_historyWritePos] = rightSum / static_cast<float>(rightCount);
                    }

                    m_historyWritePos = (m_historyWritePos + 1) % HISTORY_SIZE;
                    ++m_historyTotalSamples;
                }
            };
            for (const auto &blk : b1)
                processBlock(blk);
            for (const auto &blk : b2)
                processBlock(blk);
        });
        gotAny = true;
    }
    return gotAny;
}

void FftProcessor::resetFormatHistory()
{
    for (auto &history : m_history) {
        history.fill(0.0f);
    }
    m_historyWritePos = 0;
    m_historyTotalSamples = 0;
    m_lastFrameAtSample = 0;
    resetBarDecay();
}

void FftProcessor::ensureFormatCache(int sampleRate)
{
    if (sampleRate == m_cachedSampleRate || sampleRate <= 0) {
        return;
    }

    const float binToFreq = static_cast<float>(sampleRate) / static_cast<float>(FFT_SIZE);
    for (auto [i, scale] : compat::views::enumerate(m_binScale)) {
        const float freq = static_cast<float>(i) * binToFreq;
        const float tilt = std::sqrt(std::max(freq, MIN_FREQ) / MIN_FREQ);
        scale = tilt / static_cast<float>(FFT_SIZE);
    }

    const float melMin = hzToMel(MIN_FREQ);
    const float melMax = hzToMel(std::min(MAX_FREQ, static_cast<float>(sampleRate) / 2.0f));

    auto buildSpecs = [&](std::span<MelBinSpec> specs) {
        for (auto [i, spec] : compat::views::enumerate(specs)) {
            const float t0 = static_cast<float>(i) / static_cast<float>(specs.size());
            const float t1 = static_cast<float>(i + 1) / static_cast<float>(specs.size());
            const float freq0 = melToHz(melMin + t0 * (melMax - melMin));
            const float freq1 = melToHz(melMin + t1 * (melMax - melMin));

            const float binIdx0 = freq0 / binToFreq;
            const float binIdx1 = freq1 / binToFreq;

            const int startBin = static_cast<int>(std::floor(binIdx0));
            const int endBin = static_cast<int>(std::ceil(binIdx1));

            spec.startBin = startBin;
            if (endBin <= startBin + 1) {
                spec.interpolate = true;
                spec.endBin = startBin + 1;
                spec.frac = binIdx0 - static_cast<float>(startBin);
            } else {
                spec.interpolate = false;
                spec.endBin = std::min(endBin, static_cast<int>(FFT_SIZE / 2));
                spec.frac = 0.0f;
            }
        }
    };

    buildSpecs(m_detailedBinSpecs);
    buildSpecs(m_barBinSpecs);
    m_cachedSampleRate = sampleRate;
}

void FftProcessor::readMonoMixWindowEndingAt(const size_t endPos, std::span<float, FFT_SIZE> out) const
{
    // endPos is the monotonic sample index of the last sample in the window.
    // The window spans [endPos - FFT_SIZE + 1, endPos].
    const size_t startPos = endPos + 1 - FFT_SIZE;
    size_t circularPos = (m_historyWritePos + HISTORY_SIZE + startPos - m_historyTotalSamples) % HISTORY_SIZE;

    for (auto &element : out) {
        element = 0.5f * (m_history[0][circularPos] + m_history[1][circularPos]);
        circularPos = (circularPos + 1) % HISTORY_SIZE;
    }
}

void FftProcessor::readChannelWindowEndingAt(const size_t endPos, const size_t channel, std::span<float, FFT_SIZE> out) const
{
    const size_t startPos = endPos + 1 - FFT_SIZE;
    size_t circularPos = (m_historyWritePos + HISTORY_SIZE + startPos - m_historyTotalSamples) % HISTORY_SIZE;

    const auto &history = m_history[channel];
    for (auto &element : out) {
        element = history[circularPos];
        circularPos = (circularPos + 1) % HISTORY_SIZE;
    }
}

bool FftProcessor::historyHasEnoughForWindow() const
{
    return m_historyTotalSamples >= FFT_SIZE;
}

float FftProcessor::getMagnitude(std::span<const std::complex<float>, FFT_SIZE / 2> fftOut, const int idx) const
{
    if (idx < 0 || idx >= static_cast<int>(fftOut.size()))
        return 0.0f;

    const float raw = (idx == 0) ? std::abs(fftOut[0].real()) : std::abs(fftOut[static_cast<size_t>(idx)]);
    return raw * m_binScale[static_cast<size_t>(idx)];
}

float FftProcessor::evalMelBin(std::span<const std::complex<float>, FFT_SIZE / 2> fftOut, MelBinSpec spec) const
{
    float maxMag = 0.0f;
    if (spec.interpolate) {
        maxMag = std::lerp(getMagnitude(fftOut, spec.startBin), getMagnitude(fftOut, spec.startBin + 1), spec.frac);
    } else {
        auto binRange = std::views::iota(spec.startBin, spec.endBin);
        if (!std::ranges::empty(binRange)) {
            maxMag = std::ranges::max(binRange | std::views::transform([&](int i) {
                                          return getMagnitude(fftOut, i);
                                      }));
        }
    }

    return 20.0f * std::log10(std::max(maxMag, 1e-6f));
}

void FftProcessor::fillDetailedBins(std::span<float> frequenciesDb, std::span<const std::complex<float>, FFT_SIZE / 2> fftOut) const
{
    for (auto [bin, spec] : std::views::zip(frequenciesDb, m_detailedBinSpecs)) {
        bin = evalMelBin(fftOut, spec);
    }
}

void FftProcessor::fillBarBins(std::span<float> barData,
                               std::span<const std::complex<float>, FFT_SIZE / 2> fftOut,
                               float decayRate,
                               std::array<float, NUM_BAR_BINS> &prevBars)
{
    for (auto [bin, spec] : std::views::zip(barData, m_barBinSpecs)) {
        bin = evalMelBin(fftOut, spec);
    }

    for (auto [prev, curr] : std::views::zip(prevBars, barData)) {
        prev = std::max(curr, prev - decayRate);
        curr = prev;
    }
}

DragonFftChannel FftProcessor::computeChannel(std::span<float, FFT_SIZE> window, FftMode mode, float decayRate, std::array<float, NUM_BAR_BINS> &prevBars)
{
    applyHannWindow(window);

    std::array<std::complex<float>, FFT_SIZE / 2> fftOut;
    transformReal(window, fftOut);

    std::array<float, DragonFftFrame::NUM_FREQUENCIES> frequenciesDb{};
    std::array<float, DragonFftFrame::NUM_BARS> barData{};

    if (mode == FftMode::DetailedOnly || mode == FftMode::Both) {
        fillDetailedBins(frequenciesDb, fftOut);
    }
    if (mode == FftMode::BarsOnly || mode == FftMode::Both) {
        fillBarBins(barData, fftOut, decayRate, prevBars);
    }

    return DragonFftChannel(frequenciesDb, barData);
}

void FftProcessor::emitFrame(const DragonFftFrame &frame)
{
    if (m_frameCallback) {
        m_frameCallback(frame);
    }
}

void FftProcessor::applyHannWindow(std::span<float> data)
{
    if (data.size() == FFT_SIZE) {
        static const std::array<float, FFT_SIZE> hannTable = [] {
            std::array<float, FFT_SIZE> table{};
            constexpr float denom = static_cast<float>(FFT_SIZE - 1);
            for (size_t i = 0; i < FFT_SIZE; ++i) {
                table[i] = 0.5f * (1.0f - std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / denom));
            }
            return table;
        }();

        for (auto [val, w] : std::views::zip(data, hannTable)) {
            val *= w;
        }
        return;
    }

    const auto size = static_cast<float>(data.size());
    for (auto [i, val] : compat::views::enumerate(data)) {
        const float window = 0.5f * (1.0f - std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / (size - 1.0f)));
        val *= window;
    }
}