/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_private_export.h"

#include <atomic>
#include <span>

/**
 * Concrete, real-time-safe per-voice PCM processing stage owned by Voice.
 *
 * Currently applies ReplayGain 2.0 linear scaling in-place on interleaved F32
 * PCM; future per-voice PCM stages (e.g., equalizer) plug into render().
 *
 * m_replayGain is atomic so the Qt main thread can update ReplayGain live
 * while the audio callback thread executes render() without locks.
 */
class DRAGONMEDIABACKEND_TESTS_EXPORT PcmProcessor
{
public:
    PcmProcessor() noexcept = default;

    void setReplayGain(float linearGain) noexcept;
    [[nodiscard]] float replayGain() const noexcept;
    void reset() noexcept;
    void render(std::span<float> pcm, int sampleRate, int channels) noexcept;

private:
    std::atomic<float> m_replayGain{1.0f};
};
