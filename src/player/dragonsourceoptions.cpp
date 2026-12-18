/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "dragonsourceoptions.h"

#include <QSharedData>

#include <algorithm>

using namespace std::chrono_literals;

class DragonSourceOptionsPrivate : public QSharedData
{
public:
    std::chrono::milliseconds crossfadeDuration{0ms};
    DragonReplayGainTags replayGain;
};

DragonSourceOptions::DragonSourceOptions()
    : d(new DragonSourceOptionsPrivate)
{
}

DragonSourceOptions::DragonSourceOptions(const DragonSourceOptions &other) = default;
DragonSourceOptions::DragonSourceOptions(DragonSourceOptions &&other) noexcept = default;
DragonSourceOptions::~DragonSourceOptions() = default;

DragonSourceOptions &DragonSourceOptions::operator=(const DragonSourceOptions &other) = default;
DragonSourceOptions &DragonSourceOptions::operator=(DragonSourceOptions &&other) noexcept = default;

bool DragonSourceOptions::operator==(const DragonSourceOptions &other) const
{
    if (d == other.d) {
        return true;
    }
    return d->crossfadeDuration == other.d->crossfadeDuration && d->replayGain == other.d->replayGain;
}

std::chrono::milliseconds DragonSourceOptions::crossfadeDuration() const
{
    return d->crossfadeDuration;
}

void DragonSourceOptions::setCrossfadeDuration(std::chrono::milliseconds duration)
{
    d->crossfadeDuration = std::clamp(duration, 0ms, MAX_CROSSFADE_DURATION);
}

DragonReplayGainTags DragonSourceOptions::replayGain() const
{
    return d->replayGain;
}

void DragonSourceOptions::setReplayGain(const DragonReplayGainTags &tags)
{
    d->replayGain = tags;
}
