/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * Integration tests for DragonPlayer pauseFadeDuration and stopFadeDuration.
 */

#include <QtCore>
#include <QtTest>

#include "helpers/fixture_generator.h"
#include "helpers/replaygain_test_utils.h"
#include "logging_timestamp_init.h"
#include "test_utils.h"

#include "player/diagnostics.h"
#include "sink/playbackpipeline.h"
#include <DragonPlayer>
#include <DragonReplayGain>

#include <QSignalSpy>
#include <QUrl>

#include <chrono>
#include <cmath>
#include <memory>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
QUrl fixtureUrl(const QString &filename)
{
    return QUrl::fromLocalFile(TestFixture::fixturePath(filename));
}
}

class TestPlayerFade : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testPropertyDefaultsClampingAndSignals();
    void testPositionFrozenDuringPauseFadeAndCatchesUpOnResume();
    void testInterruptionsDuringPauseFade_data();
    void testInterruptionsDuringPauseFade();
    void testInterruptionsDuringStopFade_data();
    void testInterruptionsDuringStopFade();
    void testStopEdgeCasesAndDestructorDuringStopFade();
    void testCrossfadePlusPauseAndStop();
    void testEofDuringPauseFadeDoesNotEmitEndOfMedia();
};

void TestPlayerFade::testPropertyDefaultsClampingAndSignals()
{
    DragonPlayer player;

    QCOMPARE(player.pauseFadeDuration(), 0ms);
    QCOMPARE(player.stopFadeDuration(), 0ms);

    QSignalSpy pauseSpy(&player, &DragonPlayer::pauseFadeDurationChanged);
    QSignalSpy stopSpy(&player, &DragonPlayer::stopFadeDurationChanged);

    // Negative clamps to 0ms (no change from default -> no signal)
    player.setPauseFadeDuration(-100ms);
    player.setStopFadeDuration(-100ms);
    QCOMPARE(player.pauseFadeDuration(), 0ms);
    QCOMPARE(player.stopFadeDuration(), 0ms);
    QCOMPARE(pauseSpy.count(), 0);
    QCOMPARE(stopSpy.count(), 0);

    // Setting valid values emits once with the new duration
    player.setPauseFadeDuration(250ms);
    player.setStopFadeDuration(400ms);
    QCOMPARE(player.pauseFadeDuration(), 250ms);
    QCOMPARE(player.stopFadeDuration(), 400ms);
    QCOMPARE(pauseSpy.count(), 1);
    QCOMPARE(pauseSpy.at(0).at(0).value<std::chrono::milliseconds>(), 250ms);
    QCOMPARE(stopSpy.count(), 1);
    QCOMPARE(stopSpy.at(0).at(0).value<std::chrono::milliseconds>(), 400ms);

    // Setting same value does not emit
    player.setPauseFadeDuration(250ms);
    player.setStopFadeDuration(400ms);
    QCOMPARE(pauseSpy.count(), 1);
    QCOMPARE(stopSpy.count(), 1);

    // Above MAX_CROSSFADE_DURATION clamps to MAX_CROSSFADE_DURATION
    player.setPauseFadeDuration(DragonSourceOptions::MAX_CROSSFADE_DURATION + 10000ms);
    player.setStopFadeDuration(DragonSourceOptions::MAX_CROSSFADE_DURATION + 10000ms);
    QCOMPARE(player.pauseFadeDuration(), DragonSourceOptions::MAX_CROSSFADE_DURATION);
    QCOMPARE(player.stopFadeDuration(), DragonSourceOptions::MAX_CROSSFADE_DURATION);
    QCOMPARE(pauseSpy.count(), 2);
    QCOMPARE(pauseSpy.at(1).at(0).value<std::chrono::milliseconds>(), DragonSourceOptions::MAX_CROSSFADE_DURATION);
    QCOMPARE(stopSpy.count(), 2);
    QCOMPARE(stopSpy.at(1).at(0).value<std::chrono::milliseconds>(), DragonSourceOptions::MAX_CROSSFADE_DURATION);

    // Another out-of-range value that clamps to the same bound does not emit
    player.setPauseFadeDuration(DragonSourceOptions::MAX_CROSSFADE_DURATION + 5000ms);
    player.setStopFadeDuration(DragonSourceOptions::MAX_CROSSFADE_DURATION + 5000ms);
    QCOMPARE(pauseSpy.count(), 2);
    QCOMPARE(stopSpy.count(), 2);
}

void TestPlayerFade::testPositionFrozenDuringPauseFadeAndCatchesUpOnResume()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    player.setPauseFadeDuration(300ms);
    QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(player.position() >= 250ms, 5000);

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);
    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    const auto frozenPos = player.position();

    // Wait for the pause fade to complete and actually pause the backend stream
    QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isPaused(), 5000);
    QCOMPARE(posSpy.count(), 0);
    QCOMPARE(player.position(), frozenPos);

    // Resume: position catches up by roughly pauseFadeDuration on the first tick(s)
    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QTRY_VERIFY_WITH_TIMEOUT(player.position() >= frozenPos + 150ms, 5000);

    // Mid-fade resume: pause with a longer fade, immediately resume before stream pauses
    player.setPauseFadeDuration(600ms);
    posSpy.clear();
    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY(!diag.playbackPipeline()->isPaused());
    QTest::qWait(80);
    QCOMPARE(posSpy.count(), 0);

    const auto midFadeFrozenPos = player.position();
    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QVERIFY(!diag.playbackPipeline()->isPaused());
    QTRY_VERIFY_WITH_TIMEOUT(player.position() > midFadeFrozenPos, 5000);

    player.stop();
}

void TestPlayerFade::testInterruptionsDuringPauseFade_data()
{
    QTest::addColumn<QString>("action");
    QTest::newRow("pause") << u"pause"_s;
    QTest::newRow("play") << u"play"_s;
    QTest::newRow("setPosition") << u"setPosition"_s;
    QTest::newRow("stop") << u"stop"_s;
    QTest::newRow("setSource") << u"setSource"_s;
}

void TestPlayerFade::testInterruptionsDuringPauseFade()
{
    QFETCH(QString, action);

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    player.setPauseFadeDuration(500ms);
    QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY(!diag.playbackPipeline()->isPaused());

    if (action == u"pause"_s) {
        player.pause();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
        QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isPaused(), 5000);
    } else if (action == u"play"_s) {
        player.play();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
        QTest::qWait(150);
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
        QVERIFY(!diag.playbackPipeline()->isPaused());
    } else if (action == u"setPosition"_s) {
        player.setPosition(1500ms);
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
        QCOMPARE(player.position(), 1500ms);
        player.play();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
        QTRY_VERIFY_WITH_TIMEOUT(player.position() >= 1500ms && diag.playbackPipeline()->isDeviceOpen(), 5000);
    } else if (action == u"stop"_s) {
        player.stop();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QCOMPARE(player.position(), 0ms);
        QVERIFY(!diag.playbackPipeline()->isDeviceOpen());
    } else if (action == u"setSource"_s) {
        QVERIFY(helper.setSourceAndWait(fixtureUrl(u"gs-3s-2c-44100hz.ogg"_s)));
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QVERIFY(helper.playAndWait());
    }

    player.stop();
}

void TestPlayerFade::testInterruptionsDuringStopFade_data()
{
    QTest::addColumn<QString>("action");
    QTest::newRow("pause") << u"pause"_s;
    QTest::newRow("play") << u"play"_s;
    QTest::newRow("setPosition") << u"setPosition"_s;
    QTest::newRow("stop") << u"stop"_s;
    QTest::newRow("setSource") << u"setSource"_s;
}

void TestPlayerFade::testInterruptionsDuringStopFade()
{
    QFETCH(QString, action);

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    player.setStopFadeDuration(500ms);
    QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

    player.stop();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QCOMPARE(player.position(), 0ms);
    QVERIFY(diag.playbackPipeline()->isCrossfading());
    QVERIFY(!diag.playbackPipeline()->isDeviceOpen());

    if (action == u"pause"_s) {
        // pause() while stopped is ignored; stop fade continues and finishes cleanly
        player.pause();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    } else if (action == u"play"_s) {
        player.play();
        QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 5000);
        QVERIFY(!diag.playbackPipeline()->isCrossfading());
        QVERIFY(diag.playbackPipeline()->isDeviceOpen());
    } else if (action == u"setPosition"_s) {
        player.setPosition(1000ms);
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QCOMPARE(player.position(), 1000ms);
        QVERIFY(!diag.playbackPipeline()->isCrossfading());
    } else if (action == u"stop"_s) {
        // Second stop() during an active stop fade leaves the fade running
        player.stop();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QVERIFY(diag.playbackPipeline()->isCrossfading());
        QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    } else if (action == u"setSource"_s) {
        QVERIFY(helper.setSourceAndWait(fixtureUrl(u"gs-3s-2c-44100hz.ogg"_s)));
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QVERIFY(!diag.playbackPipeline()->isCrossfading());
    }

    player.stop();
}

void TestPlayerFade::testStopEdgeCasesAndDestructorDuringStopFade()
{
    // 1. At 0ms stopFadeDuration, stop() after EndOfMedia still transitions to LoadedMedia.
    {
        DragonPlayer player;
        PlayerHelper helper(&player);

        QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
        QVERIFY(helper.playAndWait());
        player.setPosition(2800ms);
        QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 5000);
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

        player.stop();
        QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadedMedia);
    }

    // 2. ~DragonPlayer() during an active stop fade tears down immediately without hanging.
    {
        auto player = std::make_unique<DragonPlayer>();
        {
            Diagnostics diag(player.get());
            PlayerHelper helper(player.get());

            player->setStopFadeDuration(2000ms);
            QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
            QVERIFY(helper.playAndWait());
            QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

            player->stop();
            QVERIFY(diag.playbackPipeline()->isCrossfading());
        }

        QElapsedTimer timer;
        timer.start();
        player.reset();
        QVERIFY2(timer.elapsed() < 1500, qPrintable(u"~DragonPlayer() took %1ms instead of tearing down immediately"_s.arg(timer.elapsed())));
    }
}

void TestPlayerFade::testCrossfadePlusPauseAndStop()
{
    // Crossfade + pause()
    {
        DragonPlayer player;
        Diagnostics diag(&player);
        PlayerHelper helper(&player);

        player.setPauseFadeDuration(200ms);
        QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
        QVERIFY(helper.playAndWait());
        QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

        DragonSourceOptions cfOpts;
        cfOpts.setCrossfadeDuration(800ms);
        player.setSource(fixtureUrl(u"gs-3s-2c-44100hz.ogg"_s), cfOpts);
        QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isDeviceOpen() && diag.playbackPipeline()->isCrossfading(), 5000);

        player.pause();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
        QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isPaused(), 5000);
        player.stop();
    }

    // Crossfade + stop()
    {
        DragonPlayer player;
        Diagnostics diag(&player);
        PlayerHelper helper(&player);

        player.setStopFadeDuration(250ms);
        QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
        QVERIFY(helper.playAndWait());
        QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

        DragonSourceOptions cfOpts;
        cfOpts.setCrossfadeDuration(800ms);
        player.setSource(fixtureUrl(u"gs-3s-2c-44100hz.ogg"_s), cfOpts);
        QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isDeviceOpen() && diag.playbackPipeline()->isCrossfading(), 5000);

        player.stop();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QVERIFY(diag.playbackPipeline()->isCrossfading());
        QVERIFY(!diag.playbackPipeline()->isDeviceOpen());
        QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    }
}

void TestPlayerFade::testEofDuringPauseFadeDoesNotEmitEndOfMedia()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    player.setPauseFadeDuration(500ms);
    QVERIFY(helper.setSourceAndWait(fixtureUrl(u"sample-3s.mp3"_s)));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioSamplesRead() > 0, 5000);

    // Seek very close to the end so EOF arrives while the pause fade is active
    player.setPosition(2850ms);
    QTest::qWait(50);

    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);
    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);

    QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isPaused(), 5000);
    QTest::qWait(200);

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY(player.status() != DragonPlayer::MediaStatus::EndOfMedia);
    for (const auto &args : statusSpy) {
        QVERIFY(args.at(0).value<DragonPlayer::MediaStatus>() != DragonPlayer::MediaStatus::EndOfMedia);
    }

    player.stop();
}

QTEST_MAIN(TestPlayerFade)
#include "test_player_fade.moc"
