/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <dragonfftframe.h>

#include <QSharedData>

#include <algorithm>
#include <array>

class DragonFftFramePrivate : public QSharedData
{
public:
    std::array<DragonFftChannel, 2> channels;
    std::size_t channelCount = 0;
    std::chrono::microseconds timestamp{};
};

DragonFftFrame::DragonFftFrame()
    : d(new DragonFftFramePrivate)
{
}

DragonFftFrame::DragonFftFrame(DragonFftChannel mono, std::chrono::microseconds timestamp)
    : d(new DragonFftFramePrivate)
{
    d->channels[0] = std::move(mono);
    d->channelCount = 1;
    d->timestamp = timestamp;
}

DragonFftFrame::DragonFftFrame(DragonFftChannel left, DragonFftChannel right, std::chrono::microseconds timestamp)
    : d(new DragonFftFramePrivate)
{
    d->channels[0] = std::move(left);
    d->channels[1] = std::move(right);
    d->channelCount = 2;
    d->timestamp = timestamp;
}

DragonFftFrame::DragonFftFrame(const DragonFftFrame &other) = default;
DragonFftFrame &DragonFftFrame::operator=(const DragonFftFrame &other) = default;
DragonFftFrame::DragonFftFrame(DragonFftFrame &&other) noexcept = default;
DragonFftFrame &DragonFftFrame::operator=(DragonFftFrame &&other) noexcept = default;
DragonFftFrame::~DragonFftFrame() = default;

std::span<const DragonFftChannel> DragonFftFrame::channels() const
{
    return std::span<const DragonFftChannel>(d->channels.data(), d->channelCount);
}

DragonSpectrumAnalyzer::ChannelMode DragonFftFrame::channelMode() const
{
    return d->channelCount == 2 ? DragonSpectrumAnalyzer::ChannelMode::Stereo : DragonSpectrumAnalyzer::ChannelMode::Mono;
}

std::chrono::microseconds DragonFftFrame::timestamp() const
{
    return d->timestamp;
}

QList<DragonFftChannel> DragonFftFrame::channelsList() const
{
    return QList<DragonFftChannel>(d->channels.begin(), d->channels.begin() + static_cast<std::ptrdiff_t>(d->channelCount));
}

std::chrono::milliseconds DragonFftFrame::timestampMs() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(d->timestamp);
}

bool DragonFftFrame::operator==(const DragonFftFrame &other) const
{
    if (d == other.d) {
        return true;
    }
    if (d->timestamp != other.d->timestamp || d->channelCount != other.d->channelCount) {
        return false;
    }
    return std::equal(d->channels.begin(), d->channels.begin() + static_cast<std::ptrdiff_t>(d->channelCount), other.d->channels.begin());
}

bool DragonFftFrame::operator!=(const DragonFftFrame &other) const
{
    return !(*this == other);
}
