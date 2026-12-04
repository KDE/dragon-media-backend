/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include "dragonmediabackend_private_export.h"

#include <QObject>
#include <QUrl>

#include <cstdint>
#include <span>
#include <stop_token>

#include <dragonicymetadata.h>

class BufferProgress;

class DRAGONMEDIABACKEND_TESTS_EXPORT Stream : public QObject
{
    Q_OBJECT
public:
    explicit Stream(QObject *parent = nullptr);
    ~Stream() override = default;

    virtual void setUrl(const QUrl &url) = 0;
    virtual void start() = 0;
    virtual void stop() = 0;

    virtual int read(std::span<uint8_t> buf, const std::stop_token &st) = 0;

    virtual qint64 seek(qint64 offset)
    {
        Q_UNUSED(offset);
        return -1;
    }

    virtual bool isSeekable() const
    {
        return false;
    }

    virtual qint64 size() const
    {
        return -1;
    }

    virtual qint64 position() const
    {
        return -1;
    }

    virtual BufferProgress *bufferProgress() const = 0;

Q_SIGNALS:
    void errorOccurred(const QString &message);
    void metadataReady(const DragonIcyMetadata &metadata);
    void streamStalled();
    void streamBuffering();
    void streamBuffered();
    void seekableChanged(bool seekable);
};
