/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "audiosink.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>

AudioSink::AudioSink(QObject *parent)
    : QObject(parent)
{
}

AudioSink::~AudioSink() = default;

void AudioSink::setStreamName(const QString &name)
{
    m_streamName = name;
}

QString AudioSink::defaultStreamName()
{
    const QString appName = QGuiApplication::applicationDisplayName();
    return appName.isEmpty() ? QStringLiteral("DragonMediaBackend") : appName;
}

QString AudioSink::resolvedStreamName() const
{
    return m_streamName.isEmpty() ? defaultStreamName() : m_streamName;
}

QString AudioSink::applicationIconName()
{
    QString name = QGuiApplication::desktopFileName();
    if (name.isEmpty() && qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        name = QGuiApplication::windowIcon().name();
    }
    return name;
}

QString AudioSink::serverConnectionError(const QString &backendName)
{
    return i18nc("@info %1 is the name of the audio backend, such as PipeWire or PulseAudio", "Failed to connect to the %1 audio server.", backendName);
}

QString AudioSink::deviceUnavailableError()
{
    return i18n("The audio output device is unavailable after a previous error.");
}

std::size_t AudioSink::preferredCallbackSamples(int sampleRate, int channels) const
{
    Q_UNUSED(sampleRate);
    Q_UNUSED(channels);
    return 0;
}

AudioSinkStream::AudioSinkStream(AudioSinkStreamRenderer &renderer, QObject *parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

AudioSinkStream::~AudioSinkStream() = default;

bool AudioSinkStream::close()
{
    if (m_closed) {
        return m_quiesced;
    }
    m_closed = true;
    m_quiesced = closeStream();
    return m_quiesced;
}
