/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <dragonfftchannel.h>

#include <QSharedData>

#include <algorithm>
#include <array>

class DragonFftChannelPrivate : public QSharedData
{
public:
    std::array<float, DragonFftChannel::NUM_FREQUENCIES> frequenciesDb{};
    std::array<float, DragonFftChannel::NUM_BARS> barData{};
    bool hasData = false;
};

DragonFftChannel::DragonFftChannel()
    : d(new DragonFftChannelPrivate)
{
}

DragonFftChannel::DragonFftChannel(std::span<const float> frequenciesDb, std::span<const float> barData)
    : d(new DragonFftChannelPrivate)
{
    const auto frequencyCount = std::min(frequenciesDb.size(), d->frequenciesDb.size());
    std::copy_n(frequenciesDb.begin(), frequencyCount, d->frequenciesDb.begin());
    const auto barCount = std::min(barData.size(), d->barData.size());
    std::copy_n(barData.begin(), barCount, d->barData.begin());
    d->hasData = true;
}

DragonFftChannel::DragonFftChannel(const DragonFftChannel &other) = default;
DragonFftChannel &DragonFftChannel::operator=(const DragonFftChannel &other) = default;
DragonFftChannel::DragonFftChannel(DragonFftChannel &&other) noexcept = default;
DragonFftChannel &DragonFftChannel::operator=(DragonFftChannel &&other) noexcept = default;
DragonFftChannel::~DragonFftChannel() = default;

std::span<const float> DragonFftChannel::frequencies() const
{
    return d->frequenciesDb;
}

std::span<const float> DragonFftChannel::bars() const
{
    return d->barData;
}

bool DragonFftChannel::isEmpty() const
{
    return !d->hasData;
}

QList<float> DragonFftChannel::barsList() const
{
    return QList<float>(d->barData.begin(), d->barData.end());
}

QList<float> DragonFftChannel::frequenciesList() const
{
    return QList<float>(d->frequenciesDb.begin(), d->frequenciesDb.end());
}

bool DragonFftChannel::operator==(const DragonFftChannel &other) const
{
    if (d == other.d) {
        return true;
    }
    return d->hasData == other.d->hasData && d->frequenciesDb == other.d->frequenciesDb && d->barData == other.d->barData;
}

bool DragonFftChannel::operator!=(const DragonFftChannel &other) const
{
    return !(*this == other);
}
