/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "dragonreplaygaintags.h"

#include <QSharedData>

#include <cmath>
#include <limits>

namespace
{
// these functions are mostly to allow resetting the values with NaN from QML:
[[nodiscard]] std::optional<double> sanitizeGain(std::optional<double> gainDb) noexcept
{
    if (gainDb && std::isfinite(*gainDb)) {
        return gainDb;
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<double> sanitizePeak(std::optional<double> peak) noexcept
{
    if (peak && std::isfinite(*peak) && *peak >= 0.0) {
        return peak;
    }
    return std::nullopt;
}

}

class DragonReplayGainTagsPrivate : public QSharedData
{
public:
    std::optional<double> trackGainDb;
    std::optional<double> trackPeak;
    std::optional<double> albumGainDb;
    std::optional<double> albumPeak;
};

DragonReplayGainTags::DragonReplayGainTags()
    : d(new DragonReplayGainTagsPrivate)
{
}

DragonReplayGainTags::DragonReplayGainTags(const DragonReplayGainTags &other) = default;
DragonReplayGainTags::DragonReplayGainTags(DragonReplayGainTags &&other) noexcept = default;
DragonReplayGainTags::~DragonReplayGainTags() = default;

DragonReplayGainTags &DragonReplayGainTags::operator=(const DragonReplayGainTags &other) = default;
DragonReplayGainTags &DragonReplayGainTags::operator=(DragonReplayGainTags &&other) noexcept = default;

bool DragonReplayGainTags::operator==(const DragonReplayGainTags &other) const
{
    if (d == other.d) {
        return true;
    }
    return d->trackGainDb == other.d->trackGainDb && d->trackPeak == other.d->trackPeak && d->albumGainDb == other.d->albumGainDb
        && d->albumPeak == other.d->albumPeak;
}

bool DragonReplayGainTags::isEmpty() const
{
    return !d->trackGainDb && !d->trackPeak && !d->albumGainDb && !d->albumPeak;
}

std::optional<double> DragonReplayGainTags::trackGainDb() const
{
    return d->trackGainDb;
}

void DragonReplayGainTags::setTrackGainDb(std::optional<double> gainDb)
{
    d->trackGainDb = sanitizeGain(gainDb);
}

std::optional<double> DragonReplayGainTags::trackPeak() const
{
    return d->trackPeak;
}

void DragonReplayGainTags::setTrackPeak(std::optional<double> peak)
{
    d->trackPeak = sanitizePeak(peak);
}

std::optional<double> DragonReplayGainTags::albumGainDb() const
{
    return d->albumGainDb;
}

void DragonReplayGainTags::setAlbumGainDb(std::optional<double> gainDb)
{
    d->albumGainDb = sanitizeGain(gainDb);
}

std::optional<double> DragonReplayGainTags::albumPeak() const
{
    return d->albumPeak;
}

void DragonReplayGainTags::setAlbumPeak(std::optional<double> peak)
{
    d->albumPeak = sanitizePeak(peak);
}

double DragonReplayGainTags::trackGainDbProperty() const
{
    return trackGainDb().value_or(std::numeric_limits<double>::quiet_NaN());
}

void DragonReplayGainTags::setTrackGainDbProperty(double value)
{
    setTrackGainDb(value);
}

void DragonReplayGainTags::resetTrackGainDb()
{
    setTrackGainDb(std::nullopt);
}

double DragonReplayGainTags::trackPeakProperty() const
{
    return trackPeak().value_or(std::numeric_limits<double>::quiet_NaN());
}

void DragonReplayGainTags::setTrackPeakProperty(double value)
{
    setTrackPeak(value);
}

void DragonReplayGainTags::resetTrackPeak()
{
    setTrackPeak(std::nullopt);
}

double DragonReplayGainTags::albumGainDbProperty() const
{
    return albumGainDb().value_or(std::numeric_limits<double>::quiet_NaN());
}

void DragonReplayGainTags::setAlbumGainDbProperty(double value)
{
    setAlbumGainDb(value);
}

void DragonReplayGainTags::resetAlbumGainDb()
{
    setAlbumGainDb(std::nullopt);
}

double DragonReplayGainTags::albumPeakProperty() const
{
    return albumPeak().value_or(std::numeric_limits<double>::quiet_NaN());
}

void DragonReplayGainTags::setAlbumPeakProperty(double value)
{
    setAlbumPeak(value);
}

void DragonReplayGainTags::resetAlbumPeak()
{
    setAlbumPeak(std::nullopt);
}
