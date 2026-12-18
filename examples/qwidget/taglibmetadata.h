/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <QString>

#include <chrono>
#include <optional>

struct TagLibTrackMetadata {
    QString title;
    QString artist;
    QString album;
    std::chrono::milliseconds duration{};
    std::optional<double> trackGainDb;
    std::optional<double> trackPeak;
    std::optional<double> albumGainDb;
    std::optional<double> albumPeak;
};

[[nodiscard]] TagLibTrackMetadata readTagLibMetadata(const QString &localFilePath);
