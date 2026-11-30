/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <optional>
#include <type_traits>

template<typename Storage>
class DRAGONMEDIABACKEND_EXPORT DragonDurationBase
{
public:
    [[nodiscard]] qint64 toMilliseconds() const;
    void setMilliseconds(qint64 milliseconds);
    [[nodiscard]] qreal toSeconds() const;
    void setSeconds(qreal seconds);
    [[nodiscard]] bool isValid() const;

protected:
    DragonDurationBase() = default;
    explicit DragonDurationBase(Storage duration)
        : m_duration(duration)
    {
    }

    Storage m_duration{};
};

extern template class DragonDurationBase<std::optional<std::chrono::milliseconds>>;
extern template class DragonDurationBase<std::chrono::milliseconds>;

/*!
 * \class DragonDuration
 * \inmodule DragonMediaBackend
 * \internal
 *
 * \brief QML adapter for std::optional<std::chrono::milliseconds> properties.
 */

/*!
 * \qmlvaluetype dragonDuration
 * \nativetype DragonDuration
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief A millisecond-precise duration value.
 *
 * dragonDuration is how the duration and position properties of
 * DragonPlayer appear in QML.
 *
 * \qml
 * DragonPlayer {
 *     id: player
 *     onPositionChanged: label.text = player.position.formatted()
 *     Component.onCompleted: player.position.seconds = 30
 * }
 * Text { id: label }
 * \endqml
 *
 * An invalid duration (for example the duration of a radio stream of
 * unknown length) reports milliseconds as 0 and valid as false, and
 * formatted() returns "--:--".
 *
 * \sa DragonPlayer::duration, DragonPlayer::position
 */

class DRAGONMEDIABACKEND_EXPORT DragonDuration : public DragonDurationBase<std::optional<std::chrono::milliseconds>>
{
    Q_GADGET
    QML_VALUE_TYPE(dragonDuration)
    QML_FOREIGN(std::optional<std::chrono::milliseconds>)
    QML_EXTENDED(DragonDuration)
    QML_STRUCTURED_VALUE

    /*!
     * \qmlproperty int org.kde.dragonmediabackend::dragonDuration::milliseconds
     *
     * The duration in milliseconds. Setting it makes the duration valid.
     */
    Q_PROPERTY(qint64 milliseconds READ toMilliseconds WRITE setMilliseconds FINAL)

    /*!
     * \qmlproperty real org.kde.dragonmediabackend::dragonDuration::seconds
     *
     * The duration in fractional seconds. Setting it makes the duration
     * valid.
     */
    Q_PROPERTY(qreal seconds READ toSeconds WRITE setSeconds FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::dragonDuration::valid
     *
     * Whether the duration is known.
     */
    Q_PROPERTY(bool valid READ isValid FINAL)

public:
    Q_INVOKABLE DragonDuration() = default;
    Q_INVOKABLE DragonDuration(qint64 milliseconds)
        : DragonDurationBase(std::chrono::milliseconds{milliseconds})
    {
    }

    /*!
     * \qmlmethod string org.kde.dragonmediabackend::dragonDuration::formatted()
     *
     * Returns the duration localized as "m:ss" below one hour or
     * "h:mm:ss" at or above it, or "--:--" when the duration is invalid.
     */
    Q_INVOKABLE [[nodiscard]] QString formatted() const;

    /*!
     * Registers QMetaType converters between std::chrono::milliseconds and
     * std::optional<std::chrono::milliseconds> once per process, so
     * value-type properties of one flavor can be assigned from the other.
     */
    static void registerMetaTypeConverters();
};

static_assert(std::is_standard_layout_v<DragonDuration>);
static_assert(sizeof(DragonDuration) == sizeof(std::optional<std::chrono::milliseconds>));
static_assert(alignof(DragonDuration) == alignof(std::optional<std::chrono::milliseconds>));

/*!
 * \class DragonKnownDuration
 * \inmodule DragonMediaBackend
 * \internal
 *
 * \brief QML adapter for std::chrono::milliseconds properties.
 */

class DRAGONMEDIABACKEND_EXPORT DragonKnownDuration : public DragonDurationBase<std::chrono::milliseconds>
{
    Q_GADGET
    QML_ANONYMOUS
    QML_FOREIGN(std::chrono::milliseconds)
    QML_EXTENDED(DragonKnownDuration)
    QML_STRUCTURED_VALUE

    Q_PROPERTY(qint64 milliseconds READ toMilliseconds WRITE setMilliseconds FINAL)
    Q_PROPERTY(qreal seconds READ toSeconds WRITE setSeconds FINAL)
    Q_PROPERTY(bool valid READ isValid CONSTANT FINAL)

public:
    Q_INVOKABLE DragonKnownDuration() = default;
    Q_INVOKABLE DragonKnownDuration(qint64 milliseconds)
        : DragonDurationBase(std::chrono::milliseconds{milliseconds})
    {
    }

    Q_INVOKABLE [[nodiscard]] QString formatted() const;
};

static_assert(std::is_standard_layout_v<DragonKnownDuration>);
static_assert(sizeof(DragonKnownDuration) == sizeof(std::chrono::milliseconds));
static_assert(alignof(DragonKnownDuration) == alignof(std::chrono::milliseconds));
