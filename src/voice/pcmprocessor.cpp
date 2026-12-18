/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "pcmprocessor.h"

#include <cmath>

void PcmProcessor::setReplayGain(float linearGain) noexcept
{
    const float sanitized = (std::isfinite(linearGain) && linearGain >= 0.0f) ? linearGain : 1.0f;
    m_replayGain.store(sanitized, std::memory_order_release);
}

float PcmProcessor::replayGain() const noexcept
{
    return m_replayGain.load(std::memory_order_acquire);
}

void PcmProcessor::reset() noexcept
{
    m_replayGain.store(1.0f, std::memory_order_release);
}

void PcmProcessor::render(std::span<float> pcm, int sampleRate, int channels) noexcept
{
    (void)sampleRate;
    (void)channels;

    const float gain = m_replayGain.load(std::memory_order_acquire);
    if (pcm.empty() || gain == 1.0f) {
        return;
    }

    for (float &sample : pcm) {
        sample *= gain;
    }
}
