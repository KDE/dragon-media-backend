/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_private_export.h"
#include "dragonreplaygain.h"
#include "dragonreplaygaintags.h"

namespace ReplayGain
{

inline constexpr double kReferenceLoudnessLufs = -18.0;
inline constexpr double kMinGainDb = -60.0;
inline constexpr double kMaxGainDb = 60.0;

struct Settings {
    DragonReplayGain::Mode mode = DragonReplayGain::Mode::Off;
    double preampDb = 0.0;
    double fallbackGainDb = 0.0;
    bool preventClipping = true;

    [[nodiscard]] bool operator==(const Settings &) const = default;
};

[[nodiscard]] DRAGONMEDIABACKEND_TESTS_EXPORT float computeLinearGain(const DragonReplayGainTags &tags, const Settings &settings) noexcept;

} // namespace ReplayGain
