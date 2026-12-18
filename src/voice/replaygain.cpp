/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "replaygain.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace ReplayGain
{

float computeLinearGain(const DragonReplayGainTags &tags, const Settings &settings) noexcept
{
    const auto mode = settings.mode;
    if (mode == DragonReplayGain::Mode::Off) {
        return 1.0f;
    }

    const auto trackGain = tags.trackGainDb();
    const auto trackPeak = tags.trackPeak();
    const auto albumGain = tags.albumGainDb();
    const auto albumPeak = tags.albumPeak();

    std::optional<double> selectedGainDb;
    std::optional<double> selectedPeak;

    if (mode == DragonReplayGain::Mode::Track) {
        if (trackGain) {
            selectedGainDb = trackGain;
            selectedPeak = trackPeak;
        } else if (albumGain) {
            selectedGainDb = albumGain;
            selectedPeak = albumPeak ? albumPeak : trackPeak;
        } else {
            selectedPeak = trackPeak;
        }
    } else {
        // DragonReplayGain::Mode::Album
        if (albumGain) {
            selectedGainDb = albumGain;
            selectedPeak = albumPeak ? albumPeak : trackPeak;
        } else if (trackGain) {
            selectedGainDb = trackGain;
            selectedPeak = trackPeak;
        } else {
            selectedPeak = trackPeak;
        }
    }

    double totalGainDb = 0.0;
    if (selectedGainDb) {
        const double preampDb = std::isfinite(settings.preampDb) ? settings.preampDb : 0.0;
        totalGainDb = *selectedGainDb + preampDb;
    } else {
        const double fallbackDb = settings.fallbackGainDb;
        totalGainDb = std::isfinite(fallbackDb) ? fallbackDb : 0.0;
    }

    if (!std::isfinite(totalGainDb)) {
        return 1.0f;
    }

    totalGainDb = std::clamp(totalGainDb, kMinGainDb, kMaxGainDb);
    double linearGain = std::pow(10.0, totalGainDb / 20.0);

    if (settings.preventClipping && selectedPeak && std::isfinite(*selectedPeak) && *selectedPeak > 0.0) {
        if (linearGain * (*selectedPeak) > 1.0) {
            linearGain = 1.0 / (*selectedPeak);
        }
    }

    if (!std::isfinite(linearGain) || linearGain < 0.0) {
        return 1.0f;
    }

    return static_cast<float>(linearGain);
}

} // namespace ReplayGain
