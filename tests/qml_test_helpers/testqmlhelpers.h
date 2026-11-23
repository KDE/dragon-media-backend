/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <DragonPlayer>
#include <DragonSpectrumAnalyzer>

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class StreamTestServer;
#ifdef DRAGON_HAVE_LIBCDIO
namespace CdImageTestUtil
{
class CdImage;
}
#endif

namespace QmlWarningCollector
{
void install();
QStringList take();
void clear();
}

class TestAnalyzerHost : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(DragonPlayer *player READ player WRITE setPlayer NOTIFY playerChanged REQUIRED)
    Q_PROPERTY(DragonSpectrumAnalyzer *analyzer READ analyzer NOTIFY analyzerChanged)

public:
    explicit TestAnalyzerHost(QObject *parent = nullptr);
    ~TestAnalyzerHost() override;

    [[nodiscard]] DragonPlayer *player() const;
    void setPlayer(DragonPlayer *player);

    [[nodiscard]] DragonSpectrumAnalyzer *analyzer() const;

Q_SIGNALS:
    void playerChanged();
    void analyzerChanged();

private:
    QPointer<DragonPlayer> m_player;
    QPointer<DragonSpectrumAnalyzer> m_analyzer;
};

class TestFixtures : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool hasCdSupport READ hasCdSupport CONSTANT)
    Q_PROPERTY(QString audioSinkEnv READ audioSinkEnv CONSTANT)

public:
    explicit TestFixtures(QObject *parent = nullptr);
    ~TestFixtures() override;

    [[nodiscard]] bool hasCdSupport() const;
    [[nodiscard]] QString audioSinkEnv() const;

    Q_INVOKABLE [[nodiscard]] QUrl fixtureUrl(const QString &fileName) const;
    Q_INVOKABLE [[nodiscard]] QString fixturePath(const QString &fileName) const;

    Q_INVOKABLE [[nodiscard]] QString createMixedCdCue();
    Q_INVOKABLE [[nodiscard]] QString createAudioCdCue(int tracks);

    Q_INVOKABLE [[nodiscard]] QUrl startMockIcyStream(const QString &streamTitle, const QString &streamUrl = {}, const QVariantMap &customFields = {});
    /**
     * Each element is a `{ title, url, customFields }` object; metadata block n
     * carries updates[min(n, updates.length - 1)], so a repeated entry exercises
     * the client-side deduplication and a changed entry the update path.
     */
    Q_INVOKABLE [[nodiscard]] QUrl startMockIcySequence(const QVariantList &updates, int metaint = 2048);
    /** Headers-only answer; call releaseStalledIcyBody() to send the audio. */
    Q_INVOKABLE [[nodiscard]] QUrl startStalledIcyStream(const QString &streamTitle);
    Q_INVOKABLE void releaseStalledIcyBody();
    Q_INVOKABLE void stopMockIcyStream();

    Q_INVOKABLE [[nodiscard]] QStringList takeQmlWarnings();
    Q_INVOKABLE void clearQmlWarnings();

private:
    [[nodiscard]] QUrl openMockIcyServer();

    std::unique_ptr<StreamTestServer> m_icyServer;
#ifdef DRAGON_HAVE_LIBCDIO
    std::unique_ptr<CdImageTestUtil::CdImage> m_cdImage;
#endif
};
