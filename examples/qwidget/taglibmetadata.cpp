/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "taglibmetadata.h"

#include <QByteArray>
#include <QFile>

#include <audioproperties.h>
#include <fileref.h>
#include <tag.h>
#include <tpropertymap.h>

#include <cmath>

using namespace Qt::StringLiterals;

namespace
{

[[nodiscard]] QString toQString(const TagLib::String &str)
{
    return QString::fromStdString(str.to8Bit(true)).trimmed();
}

[[nodiscard]] std::optional<QString> firstProperty(const TagLib::PropertyMap &props, const char *key)
{
    const auto it = props.find(key);
    if (it == props.end() || it->second.isEmpty()) {
        return std::nullopt;
    }
    const QString value = toQString(it->second.front());
    if (value.isEmpty()) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] std::optional<double> parseGainDb(const QString &raw)
{
    QString s = raw.trimmed();
    if (s.endsWith("db"_L1, Qt::CaseInsensitive)) {
        s.chop(2);
        s = s.trimmed();
    }
    bool ok = false;
    const double value = s.toDouble(&ok);
    if (!ok || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] std::optional<double> parseR128GainDb(const QString &raw)
{
    bool ok = false;
    const double q78 = raw.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(q78)) {
        return std::nullopt;
    }
    // RFC 7845 Opus R128_*_GAIN is Q7.8 fixed-point relative to -23.0 LUFS;
    // convert to dB relative to ReplayGain 2.0's -18.0 LUFS reference.
    return q78 / 256.0 + 5.0;
}

[[nodiscard]] std::optional<double> parsePeak(const QString &raw)
{
    bool ok = false;
    const double value = raw.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(value) || value < 0.0) {
        return std::nullopt;
    }
    return value;
}

} // namespace

TagLibTrackMetadata readTagLibMetadata(const QString &localFilePath)
{
    TagLibTrackMetadata metadata;
    if (localFilePath.isEmpty()) {
        return metadata;
    }

    const QByteArray encodedPath = QFile::encodeName(localFilePath);
    TagLib::FileRef file(encodedPath.constData(), true, TagLib::AudioProperties::Fast);
    if (file.isNull()) {
        return metadata;
    }

    if (const TagLib::Tag *tag = file.tag()) {
        metadata.title = toQString(tag->title());
        metadata.artist = toQString(tag->artist());
        metadata.album = toQString(tag->album());
    }

    if (const TagLib::AudioProperties *audioProps = file.audioProperties()) {
        const int lengthMs = audioProps->lengthInMilliseconds();
        if (lengthMs > 0) {
            metadata.duration = std::chrono::milliseconds{lengthMs};
        }
    }

    const TagLib::PropertyMap props = file.properties();

    if (const auto raw = firstProperty(props, "REPLAYGAIN_TRACK_GAIN")) {
        metadata.trackGainDb = parseGainDb(*raw);
    } else if (const auto r128 = firstProperty(props, "R128_TRACK_GAIN")) {
        metadata.trackGainDb = parseR128GainDb(*r128);
    }

    if (const auto raw = firstProperty(props, "REPLAYGAIN_TRACK_PEAK")) {
        metadata.trackPeak = parsePeak(*raw);
    }

    if (const auto raw = firstProperty(props, "REPLAYGAIN_ALBUM_GAIN")) {
        metadata.albumGainDb = parseGainDb(*raw);
    } else if (const auto r128 = firstProperty(props, "R128_ALBUM_GAIN")) {
        metadata.albumGainDb = parseR128GainDb(*r128);
    }

    if (const auto raw = firstProperty(props, "REPLAYGAIN_ALBUM_PEAK")) {
        metadata.albumPeak = parsePeak(*raw);
    }

    return metadata;
}
