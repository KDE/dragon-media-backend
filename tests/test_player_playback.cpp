/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * Playback state-transition tests for DragonPlayer.
 *
 */

#include <QtCore>
#include <QtTest>

#include "helpers/fixture_generator.h"
#include "logging_timestamp_init.h"
#include "test_utils.h"

#include "fft/pcmblock.h"
#include "player/diagnostics.h"
#include "player/pipe.h"
#include "sink/playbackpipeline.h"
#include <DragonPlayer>

#include <QSignalSpy>
#include <QUrl>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
std::chrono::milliseconds maxBackwardStep(const QSignalSpy &spy)
{
    std::chrono::milliseconds maxBackward{0};
    std::optional<std::chrono::milliseconds> prev;
    for (const auto &args : spy) {
        const std::chrono::milliseconds pos = args.at(0).value<std::chrono::milliseconds>();
        if (prev) {
            maxBackward = std::max(maxBackward, *prev - pos);
        }
        prev = pos;
    }
    return maxBackward;
}
}

class TestPlayerPlayback : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testPositionTimerEmitsDuringPlayback();
    void testSeekWithRealAudio();
    void testSeekNearEndSnapsToDuration();
    void testPositionFrozenWhilePaused();
    void testSetPositionWhilePausedThenResume();
    void testSetPositionClampedToDuration();
    void testPositionResetsOnGaplessTransition();
    void testStopResetsPositionToZero();

    void testSetSourceDoesNotEmitPlayingState();
    void testSetSourceWhilePlayingEmitsStoppedState();
    void testPlayWithNoSourceIsNoOp();

    void testPlayDuringLoadingDefers();
    void testPauseDuringLoadingDefers();
    void testStopDuringLoadingDefers();
    void testDeferredStateResetOnNewSource();

    void testPauseFromPlayingState();
    void testStopFromPlayingStateDoesNotEmitLoadedMedia();
    void testPlayFromPausedStateResumes();
    void testMultiplePlayCallsIdempotent();
    void testPlayAfterStopRestartsDecoder();

    void testSetSourceWhilePlayingStopsOldTrack();
    void testEndOfMediaTransitionsToStoppedState();
    void testPlayAtEndOfMediaRestarts();

    void testPlayDuringLoadingStartsAudioOnComplete();
    void testStopDuringLoadingPreventsAudioStart();
    void testPlayThenStopDuringLoadingCancelsStart();
    void testStopDuringLoadingThenPlayPlays();

    void testSignalOrderOnSetSource();
    void testSignalPresenceOnStop();

    void testDeferredPlayIntentDuringFormatResolution();
    void testSetSourceThenPlayFirstTrack();
    void testPlayNextTrackAfterStop();
    void testPlayRapidNextNext();

    void testSeekWhilePausedReachesEos();

    void testSeekNearEndThenElisaStyleAdvancePlays();

    void testEndOfMediaAdvanceAcrossFormatChange();
    void testPlayRapidCrossfadeRetrigger();
    void testDemotedCrossfadeWriterDoesNotCorruptProducerState();
    void testCrossfadeSlotStreamEpochFollowsClock();
    void testClearSourceDuringCrossfadeStopsPlayback();
    void testFadeInFromStoppedState();
    void testSeekNearEosAndPostDecodeEofTail();
    void testStopDuringLoadingMediaThenPlayReachesEos();
    void testPausePlayDuringCrossfadeLoadingFreezesPosition();
    void testFatalDecodeErrorDuringCrossfadeStopsFadingVoice();
    void testSetDifferentSourceWhilePlayingClosesDeviceAndStaysStopped();
    void testSeekWhileStoppedDoesNotOpenDeviceAndPlaysFromTarget();
    void testCrossfadeOutgoingReachesNaturalEofEarly();
    void testCrossfadeClearsPreWarmedNextSource();
    void testSequentialCrossfadesRecycleFadingSlot();
    void testReplayGainScalesPcmWithoutTouchingVolume();
    void testReplayGainCrossfadeBetweenDifferentGains();
    void testReplayGainGaplessNextSourceOptions();
    void testReplayGainPreservedOnStopAndEndOfMediaReload();
    void testReplayGainLiveToggleDuringPlayback();
};

void TestPlayerPlayback::testPositionTimerEmitsDuringPlayback()
{
    DragonPlayer player;
    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    player.play();
    QTRY_VERIFY(player.playbackState() == DragonPlayer::PlaybackState::PlayingState);
    QTest::qWait(300);

    QVERIFY2(posSpy.count() > 0, "positionChanged must be emitted during playback");
    QVERIFY2(player.position() > 0ms, "position() must have advanced from 0 during playback");

    player.stop();
}

void TestPlayerPlayback::testSeekWithRealAudio()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QTest::qWait(200);

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);
    player.setPosition(1000ms);

    VERIFY_POSITION_NEAR(player.position(), 1000ms, 50ms);

    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() >= 1000ms, 5000);

    QTest::qWait(700);
    QVERIFY2(player.position() > 1000ms, "Position must keep advancing after seek");

    VERIFY_POSITION_NEAR(player.position(), diag.audioPosition(), 250ms);

    const std::chrono::milliseconds backward = maxBackwardStep(posSpy);
    QVERIFY2(backward < 300ms, qPrintable(u"Position jumped backwards by %1ms after seek"_s.arg(backward.count())));

    player.stop();
}

void TestPlayerPlayback::testSeekNearEndSnapsToDuration()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    const std::chrono::milliseconds duration = player.duration().value_or(0ms);
    QVERIFY2(duration > 2000ms, qPrintable(u"Fixture must be longer than 2s, got %1ms"_s.arg(duration.count())));

    QTest::qWait(200);

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);
    QElapsedTimer clock;
    player.setPosition(duration - 1000ms);
    clock.start();

    QVERIFY2(helper.waitForEndOfMedia(10000), "Seeking near the end must still reach EndOfMedia");
    const qint64 elapsed = clock.elapsed();

    QVERIFY2(
        elapsed >= 500 && elapsed < 1800,
        qPrintable(u"EndOfMedia arrived %1ms after seeking to %2ms of a %3ms track"_s.arg(elapsed).arg((duration - 1000ms).count()).arg(duration.count())));

    QCOMPARE(player.position(), duration);
    QVERIFY2(posSpy.count() > 0, "positionChanged must be emitted after seek");
    QCOMPARE(posSpy.last().at(0).value<std::chrono::milliseconds>(), duration);
    for (const auto &args : posSpy) {
        const std::chrono::milliseconds pos = args.at(0).value<std::chrono::milliseconds>();
        QVERIFY2(pos <= duration + 50ms, qPrintable(u"Position %1ms exceeded duration %2ms"_s.arg(pos.count()).arg(duration.count())));
    }

    player.stop();
}

void TestPlayerPlayback::testPositionFrozenWhilePaused()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(300);

    QVERIFY(helper.pauseAndWait());
    const std::chrono::milliseconds pausedPos = player.position();
    QVERIFY2(pausedPos > 0ms, "Position must have advanced before pause");

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);
    QTest::qWait(400);
    QCOMPARE(posSpy.count(), 0);
    QCOMPARE(player.position(), pausedPos);

    QVERIFY(helper.playAndWait());
    QTest::qWait(300);
    QVERIFY2(player.position() > pausedPos, "Position must resume advancing after play");
    QVERIFY2(player.position() < pausedPos + 1000ms,
             qPrintable(u"Position must not leap forward after resume: paused at %1ms, now %2ms"_s.arg(pausedPos.count()).arg(player.position().count())));

    player.stop();
}

void TestPlayerPlayback::testSetPositionWhilePausedThenResume()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(200);
    QVERIFY(helper.pauseAndWait());

    player.setPosition(1500ms);
    VERIFY_POSITION_NEAR(player.position(), 1500ms, 50ms);

    QTest::qWait(300);
    VERIFY_POSITION_NEAR(player.position(), 1500ms, 50ms);

    QVERIFY(helper.playAndWait());
    QTest::qWait(700);
    QVERIFY2(player.position() >= 1500ms, qPrintable(u"Position must resume from the seek target, got %1ms"_s.arg(player.position().count())));
    QVERIFY2(player.position() < 2500ms, qPrintable(u"Position must not leap forward after resume, got %1ms"_s.arg(player.position().count())));
    VERIFY_POSITION_NEAR(player.position(), diag.audioPosition(), 250ms);

    player.stop();
}

void TestPlayerPlayback::testSetPositionClampedToDuration()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY2(player.duration(), "Duration must be known after load");
    const std::chrono::milliseconds duration = *player.duration();

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);

    player.setPosition(duration + 5000ms);
    QCOMPARE(player.position(), duration);
    QCOMPARE(posSpy.last().at(0).value<std::chrono::milliseconds>(), duration);

    player.setPosition(-500ms);
    QCOMPARE(player.position(), 0ms);
    QCOMPARE(posSpy.last().at(0).value<std::chrono::milliseconds>(), 0ms);

    player.stop();
}

void TestPlayerPlayback::testPositionResetsOnGaplessTransition()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    helper.setNextSource(u"gs-3s-2c-44100hz.ogg"_s);
    QVERIFY(helper.playAndWait());

    QVERIFY2(helper.waitForTrackChange(15000), "Gapless transition must occur");

    QVERIFY2(player.position() < 700ms, qPrintable(u"Position must reset at gapless transition, got %1ms"_s.arg(player.position().count())));

    const std::chrono::milliseconds afterChange = player.position();
    QTest::qWait(800);
    QVERIFY2(player.position() > afterChange, "Position must advance on the new track");
    VERIFY_POSITION_NEAR(player.position(), diag.audioPosition(), 250ms);

    player.stop();
}

void TestPlayerPlayback::testStopResetsPositionToZero()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(300);
    QVERIFY2(player.position() > 0ms, "Position must have advanced before stop");

    QSignalSpy posSpy(&player, &DragonPlayer::positionChanged);
    player.stop();
    QCOMPARE(player.position(), 0ms);
    QVERIFY2(posSpy.count() > 0, "stop() must emit positionChanged(0)");
    QCOMPARE(posSpy.last().at(0).value<std::chrono::milliseconds>(), 0ms);

    const int spyCountAfterStop = posSpy.count();
    player.stop();
    QCOMPARE(player.position(), 0ms);
    QCOMPARE(posSpy.count(), spyCountAfterStop);
}

void TestPlayerPlayback::testSetSourceDoesNotEmitPlayingState()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QCOMPARE(stateSpy.count(), 0);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(!diag.isAudioActive(), "Audio must NOT be open without play()");
}

void TestPlayerPlayback::testSetSourceWhilePlayingEmitsStoppedState()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(stateSpy.count() >= 1, 5000);

    auto firstState = stateSpy.at(0).at(0).value<DragonPlayer::PlaybackState>();
    QCOMPARE(firstState, DragonPlayer::PlaybackState::StoppedState);

    QVERIFY2(SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::LoadingMedia), "setSource() must emit LoadingMedia status");

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testPlayWithNoSourceIsNoOp()
{
    DragonPlayer player;
    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);

    player.play();
    QCOMPARE(stateSpy.count(), 0);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testPlayDuringLoadingDefers()
{
    DragonPlayer player;
    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(stateSpy.count(), 0);

    player.play();
    QCOMPARE(stateSpy.count(), 0);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QTRY_VERIFY(stateSpy.count() == 1);
    QCOMPARE(stateSpy.at(0).at(0).value<DragonPlayer::PlaybackState>(), DragonPlayer::PlaybackState::PlayingState);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
}

void TestPlayerPlayback::testPauseDuringLoadingDefers()
{
    DragonPlayer player;
    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(stateSpy.count(), 0);

    player.pause();
    QCOMPARE(stateSpy.count(), 0);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QTRY_VERIFY(stateSpy.count() == 1);
    QCOMPARE(stateSpy.at(0).at(0).value<DragonPlayer::PlaybackState>(), DragonPlayer::PlaybackState::PausedState);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
}

void TestPlayerPlayback::testStopDuringLoadingDefers()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(stateSpy.count(), 0);

    player.stop();
    QCOMPARE(stateSpy.count(), 0);
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadingMedia);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(player.duration().value_or(0ms) > 0ms, "stop() must not cancel an in-flight load; the load must complete for real");
    QVERIFY2(!diag.isAudioActive(), "Audio must NOT be open after stop() during loading");
}

void TestPlayerPlayback::testDeferredStateResetOnNewSource()
{
    DragonPlayer player;
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    player.play();

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testPauseFromPlayingState()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.pause();

    QCOMPARE(stateSpy.count(), 1);
    QCOMPARE(stateSpy.at(0).at(0).value<DragonPlayer::PlaybackState>(), DragonPlayer::PlaybackState::PausedState);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY2(diag.isAudioActive(), "Audio should stay open after pause");

    player.stop();
}

void TestPlayerPlayback::testStopFromPlayingStateDoesNotEmitLoadedMedia()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);

    player.stop();

    QTRY_VERIFY(stateSpy.count() >= 1);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(!diag.isAudioActive(), "Audio should be closed after stop()");

    QVERIFY2(!SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::LoadedMedia),
             "stop() must NOT emit LoadedMedia if already LoadedMedia per Qt dedup");
}

void TestPlayerPlayback::testPlayFromPausedStateResumes()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QTest::qWait(300);
    const std::chrono::milliseconds posBefore = player.position();

    QVERIFY(helper.pauseAndWait());
    QTest::qWait(200);

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.play();

    QCOMPARE(stateSpy.count(), 1);
    QCOMPARE(stateSpy.at(0).at(0).value<DragonPlayer::PlaybackState>(), DragonPlayer::PlaybackState::PlayingState);

    QVERIFY2(player.position() >= posBefore, qPrintable(u"Position should not reset: was %1, now %2"_s.arg(posBefore.count()).arg(player.position().count())));

    player.stop();
}

void TestPlayerPlayback::testMultiplePlayCallsIdempotent()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.play();
    player.play();
    player.play();
    QTest::qWait(100);

    QCOMPARE(stateSpy.count(), 0);
    player.stop();
}

void TestPlayerPlayback::testPlayAfterStopRestartsDecoder()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(300);

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.stop();
    QTRY_VERIFY_WITH_TIMEOUT(stateSpy.count() >= 1, 3000);
    QVERIFY(player.playbackState() == DragonPlayer::PlaybackState::StoppedState);

    stateSpy.clear();
    player.play();

    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(stateSpy.count() >= 1, 5000);

    QVERIFY2(SignalSpyHelper::containsTransition(stateSpy, DragonPlayer::PlaybackState::PlayingState, DragonPlayer::PlaybackState::StoppedState),
             "Must transition from StoppedState to PlayingState after play()");

    player.stop();
}

void TestPlayerPlayback::testSetSourceWhilePlayingStopsOldTrack()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(stateSpy.count() >= 1, 5000);

    QVERIFY2(SignalSpyHelper::containsTransition(stateSpy, DragonPlayer::PlaybackState::StoppedState, DragonPlayer::PlaybackState::PlayingState),
             "setSource() while playing must emit playbackStateChanged(StoppedState, PlayingState)");

    QVERIFY2(!SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::LoadedMedia),
             "setSource(sameUrl) while playing must NOT emit LoadedMedia from implicit stop (dedup)");
    QVERIFY2(!SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::LoadingMedia),
             "setSource(sameUrl) must NOT emit LoadingMedia (early return)");

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testEndOfMediaTransitionsToStoppedState()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::EndOfMedia, 10000);

    QVERIFY2(SignalSpyHelper::containsTransition(stateSpy, DragonPlayer::PlaybackState::StoppedState, DragonPlayer::PlaybackState::PlayingState),
             "End of media must emit playbackStateChanged(StoppedState, PlayingState)");
    QVERIFY2(SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::EndOfMedia), "End of media must emit EndOfMedia status");

    QTRY_COMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testPlayAtEndOfMediaRestarts()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::EndOfMedia, 15000);
    QTRY_COMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QSignalSpy stateSpy(&player, &DragonPlayer::playbackStateChanged);
    player.play();

    QTRY_VERIFY(stateSpy.count() >= 1);
    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);
    VERIFY_POSITION_NEAR(player.position(), 0ms, 200ms);

    player.stop();
}

void TestPlayerPlayback::testPlayDuringLoadingStartsAudioOnComplete()
{
    DragonPlayer player;
    Diagnostics diag(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));

    player.play();

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);

    QVERIFY2(diag.isAudioActive(), "play() during LoadingMedia must start audio when init completes");

    player.stop();
}

void TestPlayerPlayback::testStopDuringLoadingPreventsAudioStart()
{
    DragonPlayer player;
    Diagnostics diag(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));

    player.stop();

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(player.duration().value_or(0ms) > 0ms, "stop() must not cancel the in-flight load; status must come from a real load");
    QVERIFY2(!diag.isAudioActive(), "stop() during LoadingMedia must prevent audio from starting");
}

void TestPlayerPlayback::testPlayThenStopDuringLoadingCancelsStart()
{
    DragonPlayer player;
    Diagnostics diag(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));

    player.play();
    player.stop();

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(player.duration().value_or(0ms) > 0ms, "stop() must not cancel the in-flight load; status must come from a real load");
    QVERIFY2(!diag.isAudioActive(), "stop() overriding play() during LoadingMedia must cancel audio start");
}

void TestPlayerPlayback::testStopDuringLoadingThenPlayPlays()
{
    DragonPlayer player;
    Diagnostics diag(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadingMedia);

    player.stop();
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadingMedia);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QVERIFY2(player.duration().value_or(0ms) > 0ms, "load must have completed for real, not been cancelled by stop()");

    player.play();
    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);
    QVERIFY2(diag.isAudioActive(), "play() after stop-during-loading must start audio from the completed load");

    player.stop();
}

void TestPlayerPlayback::testSignalOrderOnSetSource()
{
    DragonPlayer player;
    SignalOrderTracker tracker(&player);
    tracker.trackStateChanges();
    tracker.trackStatusChanges();
    tracker.trackSourceChanges();
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QVERIFY2(tracker.contains(u"statusChanged(LoadingMedia)"_s), "setSource() must emit LoadingMedia");
    QVERIFY2(tracker.contains(u"sourceChanged()"_s), "setSource() must emit sourceChanged");
    QVERIFY2(tracker.verifyOrder(u"statusChanged(LoadingMedia)"_s, u"sourceChanged()"_s), "LoadingMedia must come before sourceChanged");
}
void TestPlayerPlayback::testSignalPresenceOnStop()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    SignalOrderTracker tracker(&player);
    tracker.trackStateChanges();
    tracker.trackStatusChanges();
    tracker.trackPositionZero();

    player.stop();
    QTRY_VERIFY(tracker.events().count() >= 1);

    QVERIFY2(tracker.containsTransition(DragonPlayer::PlaybackState::StoppedState, DragonPlayer::PlaybackState::PlayingState),
             "stop() must emit playbackStateChanged(StoppedState, PlayingState)");
    QVERIFY2(!tracker.contains(u"statusChanged(LoadedMedia)"_s), "stop() must NOT emit LoadedMedia (dedup)");
}

void TestPlayerPlayback::testDeferredPlayIntentDuringFormatResolution()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    player.play();

    QVERIFY(helper.waitForState(DragonPlayer::PlaybackState::PlayingState, 10000));
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadedMedia);
    QVERIFY(diag.isAudioActive());

    player.stop();
}

void TestPlayerPlayback::testSetSourceThenPlayFirstTrack()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    player.stop();
}

void TestPlayerPlayback::testPlayNextTrackAfterStop()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    player.stop();
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    player.play();

    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QVERIFY(diag.isAudioActive());

    player.stop();
}

void TestPlayerPlayback::testPlayRapidNextNext()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY2(diag.isAudioActive(), "Audio should be active during first track (mp3)");

    player.stop();
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QVERIFY2(diag.isAudioActive(), "Audio should be active during second track (ogg)");

    player.stop();
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.aac"_s)));
    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QVERIFY2(diag.isAudioActive(), "Audio should be active during third track (aac)");

    player.stop();
}

void TestPlayerPlayback::testSeekWhilePausedReachesEos()
{
    DragonPlayer player;
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    QTest::qWait(1000);

    QVERIFY(helper.pauseAndWait());

    QTest::qWait(200);

    player.setPosition(2000ms);

    QTest::qWait(200);

    QVERIFY(helper.playAndWait());

    QVERIFY2(helper.waitForEndOfMedia(5000), "Track must reach EndOfMedia after a seek while paused");

    player.stop();
}

void TestPlayerPlayback::testSeekNearEndThenElisaStyleAdvancePlays()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    const std::chrono::milliseconds duration = player.duration().value_or(0ms);
    QVERIFY2(duration > 2000ms, qPrintable(u"Fixture must be longer than 2s, got %1ms"_s.arg(duration.count())));

    QTest::qWait(200);
    // Dragging the progress slider to its very end seeks exactly to duration.
    player.setPosition(duration);

    QVERIFY2(helper.waitForEndOfMedia(10000), "Seeking near the end must still reach EndOfMedia");
    QTRY_COMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    // Elisa-style advance: set the next track as the new source, then play().
    // Elisa's play() arrives through several queued singleshots after the
    // track loaded (triggerPlay on LoadedMedia), so defer the call the same
    // way; calling play() during LoadingMedia would take a different path.
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTimer::singleShot(0, &player, [&player]() {
        player.play();
    });

    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);

    const bool advanced = QTest::qWaitFor(
        [&diag]() {
            return diag.audioPosition() > 500ms;
        },
        5000);
    QVERIFY2(advanced,
             qPrintable(u"Next track must actually play: position=%1ms audioPosition=%2ms"_s.arg(player.position().count()).arg(diag.audioPosition().count())));
    QVERIFY2(diag.isAudioActive(), "Audio must be active on the track after an Elisa-style advance");

    player.stop();
}

void TestPlayerPlayback::testEndOfMediaAdvanceAcrossFormatChange()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto fixtureA = FixtureGenerator::makeEndMarkerFixture(96000, 2, 96000);
    const auto fixtureB = FixtureGenerator::makeStartMarkerFixture(44100, 2, 44100);
    QVERIFY2(!fixtureA.filePath.isEmpty() && QFile::exists(fixtureA.filePath), "96kHz fixture must be generated");
    QVERIFY2(!fixtureB.filePath.isEmpty() && QFile::exists(fixtureB.filePath), "44.1kHz fixture must be generated");

    QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(fixtureA.filePath)));
    QVERIFY(helper.playAndWait());

    QVERIFY2(helper.waitForEndOfMedia(15000), "Track A must reach EndOfMedia naturally");
    QTRY_COMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QVERIFY2(!diag.playbackPipeline()->isDeviceOpen(), "Natural end of media must close the device");

    player.setSource(QUrl::fromLocalFile(fixtureB.filePath));
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTimer::singleShot(0, &player, [&player]() {
        player.play();
    });

    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState, 10000);
    QVERIFY2(diag.playbackPipeline()->hasFormat(44100, 2),
             "play() after an end-of-media track change must reopen the sink at the new track's sample rate to avoid chimpmunks");

    const bool advanced = QTest::qWaitFor(
        [&diag]() {
            return diag.audioPosition() > 300ms;
        },
        5000);
    QVERIFY2(advanced, qPrintable(u"Audio must actually flow after the reopen: audioPosition=%1ms"_s.arg(diag.audioPosition().count())));

    player.stop();

    QFile::remove(fixtureA.filePath);
    QFile::remove(fixtureB.filePath);
}

void TestPlayerPlayback::testPlayRapidCrossfadeRetrigger()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));
    const auto urlC = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.aac"_s));
    const auto urlD = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-1c-44100hz.flac"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QVERIFY2(diag.isAudioActive(), "Track A must be active");

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(500ms);

    // Rapid re-trigger across slots: A -> B -> C -> D
    player.setSource(urlB, opts);
    player.setSource(urlC, opts);
    player.setSource(urlD, opts);

    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlD, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    const bool advanced = QTest::qWaitFor(
        [&diag]() {
            return diag.audioPosition() > 200ms;
        },
        5000);
    QVERIFY2(advanced, "Audio must advance and play on final track D");
    QVERIFY2(diag.isAudioActive(), "Audio must remain active on track D");

    player.stop();
}

void TestPlayerPlayback::testDemotedCrossfadeWriterDoesNotCorruptProducerState()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));
    const auto urlC = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.aac"_s));

    DragonSourceOptions optsA;
    optsA.setCrossfadeDuration(500ms);
    QVERIFY(helper.setSourceAndWait(urlA, optsA));
    QVERIFY(helper.playAndWait());
    QVERIFY2(diag.isAudioActive(), "Track A must be active");

    QTest::qWait(200);

    // Crossfade to B with a wide fade-out window (2000ms), then immediately setSource(C).
    // The A -> B arm plus C's re-trigger leaves B's decode thread as the demoted writer mid-gate.
    DragonSourceOptions optsB;
    optsB.setCrossfadeDuration(2000ms);
    DragonSourceOptions optsC;
    optsC.setCrossfadeDuration(500ms);
    player.setSource(urlB, optsB);
    player.setSource(urlC, optsC);

    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlC, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    // Option A consistency check: once track C latches, primary slot epoch must match clock epoch
    QTRY_COMPARE_WITH_TIMEOUT(diag.primarySlotStreamEpoch(), diag.streamEpoch(), 5000);

    // Let C play to completion (reaching EndOfMedia)
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::EndOfMedia, 10000);

    // Invariant: EOS fired and producerSamples() equals exactly the samples read at EOF.
    // If B's demoted decode thread had erroneously stamped C's epoch, producerSamples() would
    // exceed audioSamplesRead() and EOS would have hung / never fired.
    const qint64 prodSamples = diag.producerSamples();
    const qint64 readSamples = diag.audioSamplesRead();
    QVERIFY(prodSamples > 0);
    QCOMPARE(prodSamples, readSamples);

    player.stop();
}

void TestPlayerPlayback::testCrossfadeSlotStreamEpochFollowsClock()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());
    QTRY_COMPARE_WITH_TIMEOUT(diag.primarySlotStreamEpoch(), diag.streamEpoch(), 5000);

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(500ms);
    player.setSource(urlB, opts);

    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlB, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);

    // After crossfade latch, primary slot's epoch matches the clock's current epoch
    QTRY_COMPARE_WITH_TIMEOUT(diag.primarySlotStreamEpoch(), diag.streamEpoch(), 5000);

    // Seeking also flushes and updates slot's epoch to the post-flush epoch once consumed
    player.setPosition(1000ms);
    QTRY_COMPARE_WITH_TIMEOUT(diag.primarySlotStreamEpoch(), diag.streamEpoch(), 5000);

    player.stop();
}

void TestPlayerPlayback::testClearSourceDuringCrossfadeStopsPlayback()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(1500ms);
    player.setSource(urlB, opts);
    QVERIFY(diag.playbackPipeline()->isCrossfading());

    // Clearing the source mid-crossfade must immediately transition to StoppedState + NoMedia.
    player.setSource(QUrl{});
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::NoMedia);
    QVERIFY(player.source().isEmpty());
    QVERIFY(!diag.playbackPipeline()->isCrossfading());
}

void TestPlayerPlayback::testFadeInFromStoppedState()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(500ms);
    QVERIFY(helper.setSourceAndWait(urlA, opts));
    QVERIFY(helper.playAndWait());

    const bool advanced = QTest::qWaitFor(
        [&diag]() {
            return diag.audioPosition() > 250ms;
        },
        5000);
    QVERIFY2(advanced, "Playback with standalone fade-in from StoppedState must advance");

    player.stop();
}

void TestPlayerPlayback::testSeekNearEosAndPostDecodeEofTail()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    // Part 1: Seek near EOF while active decoding is running reaches EndOfMedia cleanly.
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 100ms, 5000);

    const auto dur = player.duration();
    QVERIFY(dur.has_value() && *dur > 1000ms);
    player.setPosition(*dur - 25ms);
    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 6000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    // Part 2: Seek after the decoder has reached Phase::Finished (!hasActiveDecoder())
    // while the buffered pipe tail is still playing out.
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());

    QTRY_VERIFY_WITH_TIMEOUT(player.playbackState() == DragonPlayer::PlaybackState::PlayingState && player.status() == DragonPlayer::MediaStatus::LoadedMedia
                                 && !diag.hasActiveDecoder(),
                             6000);

    player.setPosition(1500ms);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 6000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testStopDuringLoadingMediaThenPlayReachesEos()
{
    EnvGuard slowOpenGuard({{"DRAGON_TEST_SLOW_OPEN", QByteArray("1")}});

    DragonPlayer player;
    Diagnostics diag(&player);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s)));
    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadingMedia);
    QTest::qWait(100);

    player.stop();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::LoadedMedia, 5000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 8000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);

    QVERIFY(diag.producerSamples() > 0);
    QCOMPARE(diag.producerSamples(), diag.audioSamplesRead());
}

void TestPlayerPlayback::testPausePlayDuringCrossfadeLoadingFreezesPosition()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    EnvGuard slowOpenGuard({{"DRAGON_TEST_SLOW_OPEN", QByteArray("1")}});
    DragonSourceOptions opts;
    opts.setCrossfadeDuration(2000ms);
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)), opts);

    QCOMPARE(player.status(), DragonPlayer::MediaStatus::LoadingMedia);
    QVERIFY(diag.playbackPipeline()->isCrossfading());
    QVERIFY(!diag.playbackPipeline()->isDeviceOpen());

    QTest::qWait(150);
    QCOMPARE(player.position(), 0ms);

    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY(diag.playbackPipeline()->isPaused());
    QTest::qWait(120);
    QCOMPARE(player.position(), 0ms);

    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QVERIFY(!diag.playbackPipeline()->isPaused());

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::LoadedMedia, 5000);
    QVERIFY(diag.playbackPipeline()->isDeviceOpen());
    QTRY_VERIFY_WITH_TIMEOUT(player.position() > 50ms, 5000);

    player.stop();
}

void TestPlayerPlayback::testFatalDecodeErrorDuringCrossfadeStopsFadingVoice()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.isAudioActive());

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(2000ms);
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"does_not_exist_crossfade_error.mp3"_s)), opts);

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::InvalidMedia, 5000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY(player.error() != DragonPlayer::Error::NoError);
    QVERIFY(!diag.playbackPipeline()->isCrossfading());
    QVERIFY(!diag.playbackPipeline()->isDeviceOpen());
}

void TestPlayerPlayback::testSetDifferentSourceWhilePlayingClosesDeviceAndStaysStopped()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QVERIFY(diag.playbackPipeline()->isDeviceOpen());

    // Switching to a different URL without crossfade while playing must close
    // the active stream immediately and remain closed in StoppedState once loaded.
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(!diag.playbackPipeline()->isDeviceOpen(), "Audio stream must close immediately on non-crossfade setSource(differentUrl)");

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTest::qWait(150);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(!diag.playbackPipeline()->isDeviceOpen(), "Audio stream must stay closed after new source finishes loading in StoppedState");
    QCOMPARE(diag.audioSamplesRead(), qint64{0});
}

void TestPlayerPlayback::testSeekWhileStoppedDoesNotOpenDeviceAndPlaysFromTarget()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY(!diag.playbackPipeline()->isDeviceOpen());

    const auto dur = player.duration();
    QVERIFY(dur.has_value() && *dur > 2500ms);

    // Seek near EOF while in StoppedState (before play() has ever been called).
    // Must not open the audio device, and once the decoder finishes buffering the
    // short remaining tail into audioPipe, play() must play from 2500ms without reloading.
    player.setPosition(2500ms);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(!diag.playbackPipeline()->isDeviceOpen(), "setPosition() in StoppedState must not open the audio device");
    VERIFY_POSITION_NEAR(player.position(), 2500ms, 50ms);

    QTRY_VERIFY_WITH_TIMEOUT(!diag.hasActiveDecoder(), 5000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY(!diag.playbackPipeline()->isDeviceOpen());

    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);
    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QVERIFY2(!SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::LoadingMedia),
             "play() after StoppedState seek near EOF must not reload the source from 0ms");
    VERIFY_POSITION_NEAR(player.position(), 2500ms, 250ms);

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 5000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
}

void TestPlayerPlayback::testCrossfadeOutgoingReachesNaturalEofEarly()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 50ms, 5000);

    const auto durA = player.duration();
    QVERIFY(durA.has_value() && *durA > 1000ms);

    // Seek near the end of track A so it reaches natural EOF well before the
    // 2500ms crossfade window expires.
    player.setPosition(*durA - 300ms);
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > *durA - 400ms, 5000);

    QSignalSpy statusSpy(&player, &DragonPlayer::statusChanged);
    DragonSourceOptions opts;
    opts.setCrossfadeDuration(2500ms);
    player.setSource(urlB, opts);
    QVERIFY(diag.playbackPipeline()->isCrossfading());

    // The fading slot's natural EndOfStream must set producerDone(true) and
    // retire the fading voice early (well before the 2500ms fade duration)
    // without triggering EndOfMedia or Stopping track B.
    QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 1800);
    QCOMPARE(player.source(), urlB);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QVERIFY2(!SignalSpyHelper::containsStatus(statusSpy, DragonPlayer::MediaStatus::EndOfMedia),
             "Outgoing track's natural EOF during crossfade must not emit EndOfMedia");

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 10000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY(diag.producerSamples() > 0);
    QCOMPARE(diag.producerSamples(), diag.audioSamplesRead());
}

void TestPlayerPlayback::testCrossfadeClearsPreWarmedNextSource()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));
    const auto urlC = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.aac"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 50ms, 5000);

    // Pre-warm a gapless next track on track A's slot before crossfading to B.
    player.setNextSource(urlC);
    QTest::qWait(150);

    const auto durA = player.duration();
    QVERIFY(durA.has_value() && *durA > 1000ms);
    player.setPosition(*durA - 300ms);
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > *durA - 400ms, 5000);

    QSignalSpy trackSpy(&player, &DragonPlayer::trackChanged);
    DragonSourceOptions opts;
    opts.setCrossfadeDuration(1500ms);
    player.setSource(urlB, opts);

    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlB, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    QCOMPARE(player.source(), urlB);
    QCOMPARE(trackSpy.count(), 0);

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 10000);
    QCOMPARE(player.source(), urlB);
    QCOMPARE(trackSpy.count(), 0);
}

void TestPlayerPlayback::testSequentialCrossfadesRecycleFadingSlot()
{
    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    const auto urlA = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.mp3"_s));
    const auto urlB = QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s));
    const auto urlC = QUrl::fromLocalFile(TestFixture::fixturePath(u"sample-3s.aac"_s));

    QVERIFY(helper.setSourceAndWait(urlA));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 100ms, 5000);

    DragonSourceOptions opts;
    opts.setCrossfadeDuration(400ms);

    // First crossfade (A -> B): A is longer than the fade, so its decoder
    // parks on a full pipe until fadingVoiceEndedCallback stops it.
    player.setSource(urlB, opts);
    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlB, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);

    // Second crossfade (B -> C): reuses slot A cleanly.
    player.setSource(urlC, opts);
    QTRY_COMPARE_WITH_TIMEOUT(player.source(), urlC, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(player.status() == DragonPlayer::MediaStatus::LoadedMedia, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);

    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 10000);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY(diag.producerSamples() > 0);
    QCOMPARE(diag.producerSamples(), diag.audioSamplesRead());
}

namespace
{

QString createToneFlac(const QString &suffix, float amplitude, int sampleRate = 44100, int channels = 2, int durationMs = 700)
{
    const int totalFrames = (sampleRate * durationMs) / 1000;
    std::vector<float> samples(static_cast<std::size_t>(totalFrames) * static_cast<std::size_t>(channels));
    for (int f = 0; f < totalFrames; ++f) {
        const float val = static_cast<float>(std::sin(2.0 * M_PI * 440.0 * static_cast<double>(f) / static_cast<double>(sampleRate))) * amplitude;
        for (int c = 0; c < channels; ++c) {
            samples[static_cast<std::size_t>(f * channels + c)] = val;
        }
    }

    QTemporaryFile tmp(QDir::tempPath() + u"/dragon-rg-"_s + suffix + u"-XXXXXX.flac"_s);
    tmp.setAutoRemove(false);
    if (!tmp.open()) {
        return {};
    }
    const QString path = tmp.fileName();
    tmp.close();

    if (!FixtureGenerator::writeFlac(path, samples, sampleRate, channels, totalFrames)) {
        QFile::remove(path);
        return {};
    }
    return path;
}

float drainPeakAmplitude(Pipe<PcmBlock> &pipe)
{
    float peak = 0.0f;
    while (pipe.consumer().readSomeWith(64, [&peak](std::span<const PcmBlock> s1, std::span<const PcmBlock> s2) {
        auto scan = [&peak](std::span<const PcmBlock> blocks) {
            for (const auto &block : blocks) {
                for (std::size_t i = 0; i < block.count; ++i) {
                    peak = std::max(peak, std::abs(block.samples[i]));
                }
            }
        };
        scan(s1);
        scan(s2);
    }) > 0) { }
    return peak;
}

} // namespace

void TestPlayerPlayback::testReplayGainScalesPcmWithoutTouchingVolume()
{
    const QString path = createToneFlac(u"scale"_s, 0.8f);
    QVERIFY(!path.isEmpty());
    const auto cleanup = qScopeGuard([&path]() {
        QFile::remove(path);
    });

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    Pipe<PcmBlock> capturePipe(256);
    diag.playbackPipeline()->setFftPipe(&capturePipe);
    const auto detachPipe = qScopeGuard([&diag]() {
        diag.playbackPipeline()->setFftPipe(nullptr);
    });

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonReplayGainTags tags;
    tags.setTrackGainDb(-6.020599913279624); // ~0.5x linear
    tags.setTrackPeak(0.8);
    DragonSourceOptions opts;
    opts.setReplayGain(tags);

    QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(path), opts));
    QVERIFY(helper.playAndWait());

    float peak = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peak = std::max(peak, drainPeakAmplitude(capturePipe));
            return peak > 0.35f;
        }(),
        5000);
    QTest::qWait(150);
    peak = std::max(peak, drainPeakAmplitude(capturePipe));

    // 0.8 * 0.5 = 0.4; must not be unscaled 0.8
    QVERIFY2(std::abs(peak - 0.4f) < 0.05f, qPrintable(QStringLiteral("expected peak ~0.4, got %1").arg(peak)));
    // Output volume must remain completely untouched
    QCOMPARE(player.audioOutput()->volume(), 1.0f);

    player.stop();
}

void TestPlayerPlayback::testReplayGainCrossfadeBetweenDifferentGains()
{
    const QString pathA = createToneFlac(u"xfadeA"_s, 0.8f, 44100, 2, 1200);
    const QString pathB = createToneFlac(u"xfadeB"_s, 0.8f, 44100, 2, 1200);
    QVERIFY(!pathA.isEmpty());
    QVERIFY(!pathB.isEmpty());
    const auto cleanup = qScopeGuard([&]() {
        QFile::remove(pathA);
        QFile::remove(pathB);
    });

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    Pipe<PcmBlock> capturePipe(512);
    diag.playbackPipeline()->setFftPipe(&capturePipe);
    const auto detachPipe = qScopeGuard([&diag]() {
        diag.playbackPipeline()->setFftPipe(nullptr);
    });

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonReplayGainTags tagsA;
    tagsA.setTrackGainDb(-12.041199826559248); // ~0.25x -> 0.2
    DragonSourceOptions optsA;
    optsA.setReplayGain(tagsA);

    QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(pathA), optsA));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 150ms, 5000);

    DragonReplayGainTags tagsB;
    tagsB.setTrackGainDb(-6.020599913279624); // ~0.5x -> 0.4
    DragonSourceOptions optsB;
    optsB.setCrossfadeDuration(250ms);
    optsB.setReplayGain(tagsB);

    player.setSource(QUrl::fromLocalFile(pathB), optsB);
    QTRY_COMPARE_WITH_TIMEOUT(player.source(), QUrl::fromLocalFile(pathB), 5000);
    QCOMPARE(player.sourceOptions(), optsB);
    QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);

    // Drain fade-in blocks, then measure steady-state Track B peak
    std::ignore = drainPeakAmplitude(capturePipe);
    float peakB = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peakB = std::max(peakB, drainPeakAmplitude(capturePipe));
            return peakB > 0.35f;
        }(),
        5000);
    QTest::qWait(100);
    peakB = std::max(peakB, drainPeakAmplitude(capturePipe));

    QVERIFY2(std::abs(peakB - 0.4f) < 0.05f, qPrintable(QStringLiteral("expected Track B peak ~0.4, got %1").arg(peakB)));
    QCOMPARE(player.audioOutput()->volume(), 1.0f);

    player.stop();
}

void TestPlayerPlayback::testReplayGainGaplessNextSourceOptions()
{
    const QString pathA = createToneFlac(u"gapA"_s, 0.8f, 44100, 2, 700);
    const QString pathB = createToneFlac(u"gapB"_s, 0.8f, 44100, 2, 700);
    QVERIFY(!pathA.isEmpty());
    QVERIFY(!pathB.isEmpty());
    const auto cleanup = qScopeGuard([&]() {
        QFile::remove(pathA);
        QFile::remove(pathB);
    });

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    Pipe<PcmBlock> capturePipe(512);
    diag.playbackPipeline()->setFftPipe(&capturePipe);
    const auto detachPipe = qScopeGuard([&diag]() {
        diag.playbackPipeline()->setFftPipe(nullptr);
    });

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonReplayGainTags tagsA;
    tagsA.setTrackGainDb(-12.041199826559248); // ~0.25x -> 0.2
    DragonSourceOptions optsA;
    optsA.setReplayGain(tagsA);

    DragonReplayGainTags tagsB;
    tagsB.setTrackGainDb(-6.020599913279624); // ~0.5x -> 0.4
    DragonSourceOptions optsB;
    optsB.setReplayGain(tagsB);

    const QUrl urlA = QUrl::fromLocalFile(pathA);
    const QUrl urlB = QUrl::fromLocalFile(pathB);

    QVERIFY(helper.setSourceAndWait(urlA, optsA));
    player.setNextSource(urlB, optsB);
    QCOMPARE(player.nextSource(), urlB);
    QCOMPARE(player.nextSourceOptions(), optsB);

    QSignalSpy trackSpy(&player, &DragonPlayer::trackChanged);
    QVERIFY(helper.playAndWait());

    // Wait for gapless transition to Track B
    QTRY_COMPARE_WITH_TIMEOUT(trackSpy.count(), 1, 10000);
    QCOMPARE(player.source(), urlB);
    QCOMPARE(player.sourceOptions(), optsB);
    QCOMPARE(player.nextSourceOptions(), DragonSourceOptions{});

    // Clear Track A samples and capture Track B steady-state peak
    std::ignore = drainPeakAmplitude(capturePipe);
    float peakB = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peakB = std::max(peakB, drainPeakAmplitude(capturePipe));
            return peakB > 0.35f;
        }(),
        5000);
    QTest::qWait(100);
    peakB = std::max(peakB, drainPeakAmplitude(capturePipe));

    QVERIFY2(std::abs(peakB - 0.4f) < 0.05f, qPrintable(QStringLiteral("expected gapless Track B peak ~0.4, got %1").arg(peakB)));
    player.stop();
}

void TestPlayerPlayback::testReplayGainPreservedOnStopAndEndOfMediaReload()
{
    const QString path = createToneFlac(u"reload"_s, 0.8f, 44100, 2, 500);
    QVERIFY(!path.isEmpty());
    const auto cleanup = qScopeGuard([&path]() {
        QFile::remove(path);
    });

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    Pipe<PcmBlock> capturePipe(512);
    diag.playbackPipeline()->setFftPipe(&capturePipe);
    const auto detachPipe = qScopeGuard([&diag]() {
        diag.playbackPipeline()->setFftPipe(nullptr);
    });

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonReplayGainTags tags;
    tags.setTrackGainDb(-6.020599913279624); // ~0.5x -> 0.4
    DragonSourceOptions opts;
    opts.setCrossfadeDuration(400ms);
    opts.setReplayGain(tags);

    QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(path), opts));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(diag.audioPosition() > 50ms, 5000);

    // stop() -> play() reload must preserve ReplayGain tags with crossfadeDuration zeroed
    player.stop();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    std::ignore = drainPeakAmplitude(capturePipe);

    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QCOMPARE(player.replayGain()->mode(), DragonReplayGain::Mode::Track);
    QCOMPARE(player.sourceOptions().replayGain(), tags);
    QCOMPARE(player.sourceOptions().crossfadeDuration(), 0ms);

    float peakAfterStop = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peakAfterStop = std::max(peakAfterStop, drainPeakAmplitude(capturePipe));
            return peakAfterStop > 0.35f;
        }(),
        5000);
    QVERIFY2(std::abs(peakAfterStop - 0.4f) < 0.05f, qPrintable(QStringLiteral("expected peak ~0.4 after stop reload, got %1").arg(peakAfterStop)));

    // Wait for EndOfMedia, then play() again
    QTRY_COMPARE_WITH_TIMEOUT(player.status(), DragonPlayer::MediaStatus::EndOfMedia, 10000);
    std::ignore = drainPeakAmplitude(capturePipe);

    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);
    QCOMPARE(player.replayGain()->mode(), DragonReplayGain::Mode::Track);
    QCOMPARE(player.sourceOptions().replayGain(), tags);
    QCOMPARE(player.sourceOptions().crossfadeDuration(), 0ms);

    float peakAfterEom = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peakAfterEom = std::max(peakAfterEom, drainPeakAmplitude(capturePipe));
            return peakAfterEom > 0.35f;
        }(),
        5000);
    QVERIFY2(std::abs(peakAfterEom - 0.4f) < 0.05f, qPrintable(QStringLiteral("expected peak ~0.4 after EndOfMedia reload, got %1").arg(peakAfterEom)));

    player.stop();
}

void TestPlayerPlayback::testReplayGainLiveToggleDuringPlayback()
{
    const QString path = createToneFlac(u"live_toggle"_s, 0.8f, 44100, 2, 2000);
    QVERIFY(!path.isEmpty());
    const auto cleanup = qScopeGuard([&path]() {
        QFile::remove(path);
    });

    DragonPlayer player;
    Diagnostics diag(&player);
    PlayerHelper helper(&player);

    Pipe<PcmBlock> capturePipe(512);
    diag.playbackPipeline()->setFftPipe(&capturePipe);
    const auto detachPipe = qScopeGuard([&diag]() {
        diag.playbackPipeline()->setFftPipe(nullptr);
    });

    // Start playing with ReplayGain Off -> unscaled 0.8 peak
    DragonReplayGainTags tags;
    tags.setTrackGainDb(-6.020599913279624); // ~0.5x -> 0.4
    DragonSourceOptions opts;
    opts.setReplayGain(tags);

    QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(path), opts));
    QVERIFY(helper.playAndWait());

    float peakOff = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            peakOff = std::max(peakOff, drainPeakAmplitude(capturePipe));
            return peakOff > 0.7f;
        }(),
        5000);
    QVERIFY2(std::abs(peakOff - 0.8f) < 0.05f, qPrintable(QStringLiteral("expected unscaled peak ~0.8, got %1").arg(peakOff)));

    // Enable ReplayGain live mid-track -> peak drops to ~0.4 without stopping playback
    player.replayGain()->setMode(DragonReplayGain::Mode::Track);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);

    float latestPeakOn = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            if (const float blockPeak = drainPeakAmplitude(capturePipe); blockPeak > 0.0f) {
                latestPeakOn = blockPeak;
            }
            return std::abs(latestPeakOn - 0.4f) < 0.05f;
        }(),
        5000);

    // Disable ReplayGain live mid-track -> peak returns to ~0.8
    player.replayGain()->setMode(DragonReplayGain::Mode::Off);
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);

    float latestPeakOff = 0.0f;
    QTRY_VERIFY_WITH_TIMEOUT(
        [&]() {
            if (const float blockPeak = drainPeakAmplitude(capturePipe); blockPeak > 0.0f) {
                latestPeakOff = blockPeak;
            }
            return std::abs(latestPeakOff - 0.8f) < 0.05f;
        }(),
        5000);

    player.stop();
}

QTEST_MAIN(TestPlayerPlayback)
#include "test_player_playback.moc"
