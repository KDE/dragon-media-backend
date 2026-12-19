/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <cmath>

namespace ReplayGainTestUtils
{

inline double dbForLinearGain(double linearGain)
{
    return 20.0 * std::log10(linearGain);
}

inline double peakCappedGain(double linearGain, double peak)
{
    return (peak > 0.0 && linearGain * peak > 1.0) ? 1.0 / peak : linearGain;
}

} // namespace ReplayGainTestUtils
