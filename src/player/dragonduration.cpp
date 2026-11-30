/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "dragonduration.h"

#include <KFormat>

#include <cmath>
#include <concepts>

namespace
{

template<typename Storage>
constexpr bool isOptionalStorage = std::same_as<Storage, std::optional<std::chrono::milliseconds>>;

template<typename Duration>
QString formatDuration(const Duration &duration)
{
    if (!duration.isValid() || duration.toMilliseconds() < 0) {
        return QStringLiteral("--:--");
    }
    // KFormat always prints the hours with DefaultDuration and folds them
    // into the minutes with FoldHours; switching at the hour mark yields
    // "3:41" below one hour and "1:01:01" at or above it.
    const KFormat format;
    const auto total = std::chrono::milliseconds{duration.toMilliseconds()};
    const auto options = total >= std::chrono::hours{1} ? KFormat::DefaultDuration : KFormat::FoldHours;
    return format.formatDuration(static_cast<quint64>(total.count()), options);
}

} // namespace

template<typename Storage>
qint64 DragonDurationBase<Storage>::toMilliseconds() const
{
    if constexpr (isOptionalStorage<Storage>) {
        return m_duration.value_or(std::chrono::milliseconds{0}).count();
    } else {
        return m_duration.count();
    }
}

template<typename Storage>
void DragonDurationBase<Storage>::setMilliseconds(qint64 milliseconds)
{
    m_duration = std::chrono::milliseconds{milliseconds};
}

template<typename Storage>
qreal DragonDurationBase<Storage>::toSeconds() const
{
    return static_cast<qreal>(toMilliseconds()) / 1000.0;
}

template<typename Storage>
void DragonDurationBase<Storage>::setSeconds(qreal seconds)
{
    if (!std::isfinite(seconds)) {
        if constexpr (isOptionalStorage<Storage>) {
            m_duration = std::nullopt;
        } else {
            m_duration = std::chrono::milliseconds{0};
        }
        return;
    }
    m_duration = std::chrono::milliseconds{std::llround(seconds * 1000.0)};
}

template<typename Storage>
bool DragonDurationBase<Storage>::isValid() const
{
    if constexpr (isOptionalStorage<Storage>) {
        return m_duration.has_value();
    } else {
        return true;
    }
}

template class DragonDurationBase<std::optional<std::chrono::milliseconds>>;
template class DragonDurationBase<std::chrono::milliseconds>;

QString DragonDuration::formatted() const
{
    return formatDuration(*this);
}

QString DragonKnownDuration::formatted() const
{
    return formatDuration(*this);
}

void DragonDuration::registerMetaTypeConverters()
{
    [[maybe_unused]] static const bool once = [] {
        QMetaType::registerConverter<std::chrono::milliseconds, std::optional<std::chrono::milliseconds>>();
        QMetaType::registerConverter<std::optional<std::chrono::milliseconds>, std::chrono::milliseconds>(
            [](std::optional<std::chrono::milliseconds> duration) {
                return duration.value_or(std::chrono::milliseconds{0});
            });
        return true;
    }();
}
