/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "testqmlhelpers.h"

#include "../streamtestserver.h"
#ifdef DRAGON_HAVE_LIBCDIO
#include "../helpers/cdimage.h"
#endif

#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>

#include <cstring>

namespace
{
QMutex &warningMutex()
{
    static QMutex mutex;
    return mutex;
}

QStringList &warningList()
{
    static QStringList warnings;
    return warnings;
}

QtMessageHandler &previousHandler()
{
    static QtMessageHandler handler = nullptr;
    return handler;
}

bool isQmlCategory(const char *category)
{
    if (!category) {
        return false;
    }
    return std::strcmp(category, "default") == 0 || std::strcmp(category, "qml") == 0 || std::strncmp(category, "qt.qml", 6) == 0;
}

void qmlWarningMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &msg)
{
    if ((type == QtWarningMsg || type == QtCriticalMsg) && isQmlCategory(context.category)) {
        const QMutexLocker lock(&warningMutex());
        warningList().append(QStringLiteral("[%1] %2").arg(QString::fromUtf8(context.category), msg));
    }
    if (auto prev = previousHandler()) {
        prev(type, context, msg);
    }
}
}

namespace QmlWarningCollector
{
void install()
{
    static bool installed = false;
    if (!installed) {
        installed = true;
        previousHandler() = qInstallMessageHandler(qmlWarningMessageHandler);
    }
}

QStringList take()
{
    const QMutexLocker lock(&warningMutex());
    QStringList out;
    out.swap(warningList());
    return out;
}

void clear()
{
    const QMutexLocker lock(&warningMutex());
    warningList().clear();
}
}

TestAnalyzerHost::TestAnalyzerHost(QObject *parent)
    : QObject(parent)
{
}

TestAnalyzerHost::~TestAnalyzerHost() = default;

DragonPlayer *TestAnalyzerHost::player() const
{
    return m_player;
}

void TestAnalyzerHost::setPlayer(DragonPlayer *player)
{
    if (m_player == player) {
        return;
    }
    m_player = player;
    if (m_analyzer) {
        delete m_analyzer;
        m_analyzer = nullptr;
    }
    if (m_player) {
        m_analyzer = new DragonSpectrumAnalyzer(m_player, this);
    }
    Q_EMIT playerChanged();
    Q_EMIT analyzerChanged();
}

DragonSpectrumAnalyzer *TestAnalyzerHost::analyzer() const
{
    return m_analyzer;
}

TestFixtures::TestFixtures(QObject *parent)
    : QObject(parent)
{
}

TestFixtures::~TestFixtures() = default;

namespace
{
QList<QPair<QByteArray, QByteArray>> icyPairs(const QVariantMap &fields)
{
    QList<QPair<QByteArray, QByteArray>> out;
    out.reserve(fields.size());
    for (auto it = fields.constBegin(); it != fields.constEnd(); ++it) {
        out.emplaceBack(it.key().toUtf8(), it.value().toString().toUtf8());
    }
    return out;
}
}

bool TestFixtures::hasCdSupport() const
{
#ifdef DRAGON_HAVE_LIBCDIO
    return true;
#else
    return false;
#endif
}

QString TestFixtures::audioSinkEnv() const
{
    return qEnvironmentVariable("DRAGON_AUDIO_SINK");
}

QUrl TestFixtures::fixtureUrl(const QString &fileName) const
{
    return QUrl::fromLocalFile(fixturePath(fileName));
}

QString TestFixtures::fixturePath(const QString &fileName) const
{
    return QDir(QStringLiteral(DRAGON_SDL_TESTS_FIXTURES_DIR)).filePath(fileName);
}

QString TestFixtures::createMixedCdCue()
{
#ifdef DRAGON_HAVE_LIBCDIO
    m_cdImage = std::make_unique<CdImageTestUtil::CdImage>(75);
    m_cdImage->addAudioTrack();
    m_cdImage->addAudioTrack();
    m_cdImage->addDataTrack();
    return m_cdImage->finish();
#else
    return {};
#endif
}

QString TestFixtures::createAudioCdCue(int tracks)
{
#ifdef DRAGON_HAVE_LIBCDIO
    m_cdImage = std::make_unique<CdImageTestUtil::CdImage>(75);
    for (int i = 0; i < tracks; ++i) {
        m_cdImage->addAudioTrack();
    }
    return m_cdImage->finish();
#else
    return {};
#endif
}

QUrl TestFixtures::openMockIcyServer()
{
    stopMockIcyStream();

    QFile fixture(fixturePath(QStringLiteral("sample-3s.mp3")));
    if (!fixture.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open sample-3s.mp3 for mock ICY stream";
        return {};
    }

    m_icyServer = std::make_unique<StreamTestServer>();
    m_icyServer->setBody(fixture.readAll());
    m_icyServer->setCloseAfterBody(false);
    if (!m_icyServer->start()) {
        m_icyServer.reset();
        return {};
    }
    return m_icyServer->url();
}

QUrl TestFixtures::startMockIcyStream(const QString &streamTitle, const QString &streamUrl, const QVariantMap &customFields)
{
    const QUrl url = openMockIcyServer();
    if (url.isEmpty()) {
        return {};
    }
    m_icyServer->setIcyMetadata(8192, streamTitle.toUtf8(), streamUrl.toUtf8(), icyPairs(customFields));
    return url;
}

QUrl TestFixtures::startMockIcySequence(const QVariantList &updates, int metaint)
{
    const QUrl url = openMockIcyServer();
    if (url.isEmpty()) {
        return {};
    }
    QList<StreamTestServer::IcyUpdate> sequence;
    for (const QVariant &entry : updates) {
        const QVariantMap row = entry.toMap();
        StreamTestServer::IcyUpdate update;
        update.title = row.value(QStringLiteral("title")).toString().toUtf8();
        update.url = row.value(QStringLiteral("url")).toString().toUtf8();
        update.customFields = icyPairs(row.value(QStringLiteral("customFields")).toMap());
        sequence.append(std::move(update));
    }
    m_icyServer->setIcyMetadataSequence(metaint, sequence);
    return url;
}

QUrl TestFixtures::startStalledIcyStream(const QString &streamTitle)
{
    const QUrl url = openMockIcyServer();
    if (url.isEmpty()) {
        return {};
    }
    if (!streamTitle.isEmpty()) {
        m_icyServer->setHeader(QByteArrayLiteral("icy-name"), streamTitle.toUtf8());
    }
    m_icyServer->setWithholdBody(true);
    return url;
}

void TestFixtures::releaseStalledIcyBody()
{
    if (m_icyServer) {
        m_icyServer->releaseWithheldBody();
    }
}

void TestFixtures::stopMockIcyStream()
{
    if (m_icyServer) {
        m_icyServer->stop();
        m_icyServer.reset();
    }
}

QStringList TestFixtures::takeQmlWarnings()
{
    return QmlWarningCollector::take();
}

void TestFixtures::clearQmlWarnings()
{
    QmlWarningCollector::clear();
}
