/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_export.h"

#include <QHash>
#include <QMetaType>
#include <QSharedDataPointer>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class DragonIcyMetadataPrivate;

/*!
 * \class DragonIcyMetadata
 * \inmodule DragonMediaBackend
 * \inheaderfile DragonIcyMetadata
 *
 * \brief \l {https://cast.readme.io/docs/icy} {ICY metadata} from radio streams.
 *
 * While an internet radio stream is played, the stream interleaves ICY
 * metadata blocks with the audio. Dragon Media Backend extracts them and
 * reports the currently playing track through
 * \l [cpp] DragonPlayer::currentPlayingForRadiosChanged().
 *
 * The well-known fields streamTitle and streamUrl are exposed directly,
 * all other fields are available through customFields(). The class is
 * implicitly shared, so copying one is cheap.
 *
 * \sa DragonPlayer::currentPlayingForRadiosChanged()
 */

/*!
 * \qmlvaluetype dragonIcyMetadata
 * \nativetype DragonIcyMetadata
 * \inqmlmodule org.kde.dragonmediabackend
 *
 * \brief ICY metadata from a radio stream.
 *
 * dragonIcyMetadata carries the \l {https://cast.readme.io/docs/icy} {ICY}
 * metadata of the track currently playing on a radio stream. It is
 * delivered by DragonPlayer::currentPlayingForRadiosChanged:
 *
 * \qml
 * DragonPlayer {
 *     onCurrentPlayingForRadiosChanged: (metadata) => {
 *         nowPlaying.text = metadata.streamTitle
 *     }
 * }
 * \endqml
 *
 * The well-known fields streamTitle and streamUrl are exposed as
 * properties; any other fields the stream provided are available in
 * C++ through customFields(). An empty value type is null, which is
 * reported by \l isNull.
 */

class DRAGONMEDIABACKEND_EXPORT DragonIcyMetadata
{
    Q_GADGET
    QML_VALUE_TYPE(dragonIcyMetadata)

    /*!
     * \qmlproperty string org.kde.dragonmediabackend::dragonIcyMetadata::streamTitle
     *
     * The ICY stream title, typically the artist and track name of the
     * song currently playing. Empty when the stream did not provide
     * one.
     */

    /*!
     * \property DragonIcyMetadata::streamTitle
     *
     * The ICY stream title, typically the artist and track name of the
     * song currently playing. Empty when the stream did not provide
     * one.
     */
    Q_PROPERTY(QString streamTitle READ streamTitle WRITE setStreamTitle FINAL)

    /*!
     * \qmlproperty string org.kde.dragonmediabackend::dragonIcyMetadata::streamUrl
     *
     * The ICY stream URL, usually the stream's home page. Empty when
     * the stream did not provide one.
     */

    /*!
     * \property DragonIcyMetadata::streamUrl
     *
     * The ICY stream URL, usually the stream's home page. Empty when
     * the stream did not provide one.
     */
    Q_PROPERTY(QString streamUrl READ streamUrl WRITE setStreamUrl FINAL)

    /*!
     * \qmlproperty var org.kde.dragonmediabackend::dragonIcyMetadata::customFields
     *
     * All custom ICY fields the stream provided, as a mapping of
     * field name to value.
     */

    /*!
     * \property DragonIcyMetadata::customFields
     *
     * All custom ICY fields the stream provided, as a mapping of
     * field name to value.
     */
    Q_PROPERTY(QVariantMap customFields READ customFieldsMap FINAL)

    /*!
     * \qmlproperty bool org.kde.dragonmediabackend::dragonIcyMetadata::isNull
     *
     * Whether the value type is empty and no metadata was set.
     */

    /*!
     * \property DragonIcyMetadata::isNull
     *
     * Whether the object was default-constructed and no metadata was
     * set.
     */
    Q_PROPERTY(bool isNull READ isNull FINAL)

public:
    /*!
     * Constructs a null metadata object. isNull() returns \c true.
     */
    DragonIcyMetadata();

    /*!
     * Copies \a other. The underlying data is implicitly shared.
     */
    DragonIcyMetadata(const DragonIcyMetadata &other);

    /*!
     * Assigns \a other to this object. The underlying data is implicitly
     * shared.
     */
    DragonIcyMetadata &operator=(const DragonIcyMetadata &other);

    ~DragonIcyMetadata();

    /*!
     * Returns the ICY stream title, typically the artist and track name
     * of the song currently playing.
     *
     * Returns an empty string if the stream did not provide a title.
     */
    [[nodiscard]] QString streamTitle() const;

    /*!
     * Sets the ICY stream title to \a title.
     */
    void setStreamTitle(const QString &title);

    /*!
     * Returns the ICY stream URL, usually the stream's home page.
     *
     * Returns an empty string if the stream did not provide a URL.
     */
    [[nodiscard]] QString streamUrl() const;

    /*!
     * Sets the ICY stream URL to \a url.
     */
    void setStreamUrl(const QString &url);

    /*!
     * Returns all custom ICY fields the stream provided, as a mapping
     * of field name to value.
     */
    // NOLINTNEXTLINE(clazy-qproperty-type-mismatch) clazy tokenizes the comma inside QHash<QString, QString>
    [[nodiscard]] QHash<QString, QString> customFields() const;

    /*!
     * Replaces the custom ICY fields with \a fields.
     */
    // NOLINTNEXTLINE(clazy-qproperty-type-mismatch) clazy tokenizes the comma inside QHash<QString, QString>
    void setCustomFields(const QHash<QString, QString> &fields);

    /*!
     * Returns \c true if this object was default-constructed and no
     * metadata was set.
     */
    [[nodiscard]] bool isNull() const;

    /*!
     * Clears all metadata, making this object null.
     */
    void clear();

    /*!
     * Returns \c true if \a other holds the same metadata.
     */
    [[nodiscard]] bool operator==(const DragonIcyMetadata &other) const;

    /*!
     * Returns \c true if \a other holds different metadata.
     */
    [[nodiscard]] bool operator!=(const DragonIcyMetadata &other) const;

private:
    [[nodiscard]] QVariantMap customFieldsMap() const;

    QSharedDataPointer<DragonIcyMetadataPrivate> d;
};

Q_DECLARE_METATYPE(DragonIcyMetadata)
