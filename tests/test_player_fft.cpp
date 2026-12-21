/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * FFT initialization and mode tests for DragonPlayer + DragonSpectrumAnalyzer.
 * Verifies lazy FFT infrastructure creation, mode toggling,
 * and frame emission behavior across track changes.
 */

#include <QtCore>
#include <QtTest>

#include "logging_timestamp_init.h"
#include "player/diagnostics.h"
#include "test_utils.h"

#include <DragonFftFrame>
#include <DragonPlayer>
#include <DragonSpectrumAnalyzer>

#include <QSignalSpy>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class TestPlayerFft : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testLazyFftInitialization();
    void testFftModeToggleCreatesInfrastructure();
    void testFftInfrastructurePersistsAcrossTrackChanges();
    void testFftOffSkipsInfrastructureOnTrackChange();
    void testFftModeBothEmitsDetailedAndBarFrames();
    void testFftFrameRateApproaches60Hz();

    void testFftHistoryResetWhenReEnabled();
    void testPlayerDestroyedBeforeAnalyzer();
    void testAnalyzerDestroyedInChangeSignals();
    void testStereoChannelMode();
    void testPauseFadeKeepsFftActiveWithoutStaleBurstOnResume();
    void testPauseFadeCancelledMidFadeKeepsFftActive();
    void testStopFadeKeepsFftActiveUntilFadeEnds();
};

void TestPlayerFft::testLazyFftInitialization()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    QCOMPARE(analyzer.mode(), DragonSpectrumAnalyzer::Mode::Off);
    QCOMPARE(analyzer.isActive(), false);

    PlayerHelper helper(&player);
    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(500);

    QVERIFY2(fftSpy.count() == 0, "FFT frames must not be emitted when mode is Off");
    QVERIFY2(!analyzer.isActive(), "Analyzer must stay inactive while mode is Off, even while playing");

    player.stop();
}

void TestPlayerFft::testFftModeToggleCreatesInfrastructure()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    QSignalSpy activeSpy(&analyzer, &DragonSpectrumAnalyzer::activeChanged);

    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);
    QCOMPARE(analyzer.isActive(), false);

    int frameCount = 0;
    QObject::connect(
        &analyzer,
        &DragonSpectrumAnalyzer::frameReady,
        &player,
        [&frameCount]() {
            ++frameCount;
        },
        Qt::QueuedConnection);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    player.play();
    QTRY_COMPARE_WITH_TIMEOUT(player.playbackState(), DragonPlayer::PlaybackState::PlayingState, 10000);

    QCOMPARE(analyzer.isActive(), true);
    QVERIFY2(std::any_of(activeSpy.begin(),
                         activeSpy.end(),
                         [](const QList<QVariant> &args) {
                             return args.at(0).toBool();
                         }),
             "activeChanged(true) must be emitted when playback starts with a non-Off mode");

    for (int waits = 0; waits < 60 && frameCount == 0; ++waits) {
        QTest::qWait(50);
    }
    int initialCount = frameCount;
    QVERIFY2(initialCount > 0, "FFT should produce frames with BarsOnly");

    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Off);
    QCOMPARE(analyzer.isActive(), false);
    frameCount = 0;
    QTest::qWait(300);
    int framesAfterOff = frameCount;
    QTest::qWait(200);
    int framesAfterMoreWait = frameCount;

    QVERIFY2(framesAfterMoreWait - framesAfterOff < 3, "FFT should stop producing frames when Off");

    frameCount = 0;
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);
    QCOMPARE(analyzer.isActive(), true);
    QVERIFY2(!activeSpy.isEmpty() && activeSpy.last().at(0).toBool(), "activeChanged(true) must be emitted when re-enabled while playing");
    QTest::qWait(500);
    QVERIFY2(frameCount > 0, "FFT frames should resume when re-enabled");

    player.stop();
}

void TestPlayerFft::testFftInfrastructurePersistsAcrossTrackChanges()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    player.play();

    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() > 0, 3000);

    fftSpy.clear();
    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    player.play();
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() > 0, 5000);

    player.stop();
}

void TestPlayerFft::testFftOffSkipsInfrastructureOnTrackChange()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);

    PlayerHelper helper(&player);
    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());
    QTest::qWait(500);

    player.setSource(QUrl::fromLocalFile(TestFixture::fixturePath(u"gs-3s-2c-44100hz.ogg"_s)));
    player.play();
    QTest::qWait(500);

    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QVERIFY2(fftSpy.count() == 0, "FFT frames must not be emitted when mode is Off, even across track changes");
    player.stop();
}

void TestPlayerFft::testFftModeBothEmitsDetailedAndBarFrames()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    PlayerHelper helper(&player);

    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait(10000));

    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);
    QCOMPARE(analyzer.isActive(), true);
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 5, 3000);

    bool sawDetailed = false;
    bool sawBars = false;
    for (int i = 0; i < fftSpy.size(); ++i) {
        QVERIFY(fftSpy.at(i).at(0).isValid());
        auto frame = fftSpy.at(i).at(0).value<DragonFftFrame>();
        QCOMPARE(frame.channelMode(), DragonSpectrumAnalyzer::ChannelMode::Mono);
        QCOMPARE(frame.channels().size(), 1u);
        const auto &channel = frame.channels()[0];
        if (std::any_of(channel.frequencies().begin(), channel.frequencies().end(), [](float v) {
                return v != 0.0f;
            }))
            sawDetailed = true;
        if (std::any_of(channel.bars().begin(), channel.bars().end(), [](float v) {
                return v != 0.0f;
            }))
            sawBars = true;
    }

    QVERIFY2(sawDetailed, "Both mode should emit frames with frequenciesDb populated");
    QVERIFY2(sawBars, "Both mode should emit frames with barData populated");

    player.stop();
}

void TestPlayerFft::testFftFrameRateApproaches60Hz()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));

    // Use a direct-connected atomic counter no event-loop backlog, no QSignalSpy overhead.
    std::atomic<int> frameCount{0};
    QObject::connect(
        &analyzer,
        &DragonSpectrumAnalyzer::frameReady,
        &player,
        [&frameCount]() {
            frameCount.fetch_add(1, std::memory_order_relaxed);
        },
        Qt::DirectConnection);

    QVERIFY(helper.playAndWait());

    // Wait for playback to finish (~3.2 seconds) plus generous drain for trailing frames
    QVERIFY(helper.waitForEndOfMedia(15000));
    QTest::qWait(500);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 200);

    const int count = frameCount.load(std::memory_order_relaxed);

    // NOTE: In CI the SDL dummy driver decodes faster than real-time, so the
    // wall-clock duration is shorter than the file length. The authoritative
    // rate verification is testFrameCountForThreeSecondsStereo in
    // test_fftprocessor.cpp, which feeds a known sample count directly.
    // This integration test is a sanity check that the full pipeline emits
    // "many" frames (catches severe Bugs like the old ~11 Hz bug).
    QVERIFY2(count >= 120, qPrintable(u"Too few FFT frames (%1) full pipeline severely underproducing (expected ~180 for 3s at 60Hz)"_s.arg(count)));
    QVERIFY2(count <= 220, qPrintable(u"Too many FFT frames (%1) possible burst emission bug"_s.arg(count)));

    player.stop();
}

void TestPlayerFft::testFftHistoryResetWhenReEnabled()
{
    // Regression test: turning FFT Off then On should not reprocess stale
    // sample history, which would cause a CPU spin and spurious frame burst.
    // The bug was in FftPipeline::setMode() not calling reset() on
    // the processor before starting the thread on the Off→On transition.

    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);

    // Track FFT frames across the entire test with a single connection.
    std::atomic<int> totalFrames{0};
    QObject::connect(
        &analyzer,
        &DragonSpectrumAnalyzer::frameReady,
        &player,
        [&totalFrames]() {
            totalFrames.fetch_add(1, std::memory_order_relaxed);
        },
        Qt::AutoConnection);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"sample-3s.mp3"_s));
    QVERIFY(helper.playAndWait());

    // Let some frames accumulate to confirm FFT is functioning,
    // but leave enough file duration for the Off→On phase (~1.7s remaining).
    QTest::qWait(800);
    int framesBeforeOff = totalFrames.load(std::memory_order_relaxed);
    QVERIFY2(framesBeforeOff > 10, qPrintable(QString::fromLatin1("Should have produced FFT frames, got %1").arg(framesBeforeOff)));

    // Turn FFT Off, then immediately back On.
    // Some queued frames may arrive from before the mode change.
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Off);

    // Turn FFT back On the file still has ~1.9 seconds remaining.
    // Count only fresh frames from this point.
    totalFrames.store(0, std::memory_order_relaxed);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);

    // Wait for fresh frames.
    QTest::qWait(800);
    int framesAfterReEnable = totalFrames.load(std::memory_order_relaxed);
    QVERIFY2(framesAfterReEnable > 0, qPrintable(QString::fromLatin1("Should produce frames after re-enabling, got 0")));

    // With the fix, history is reset so frames come from fresh data only.
    // Without the fix, this could be >100 (reprocessing the backlog).
    QVERIFY2(framesAfterReEnable < 80,
             qPrintable(QString::fromLatin1("Expected <80 frames after re-enable (fresh data only), got %1").arg(framesAfterReEnable)));

    player.stop();
}

void TestPlayerFft::testPlayerDestroyedBeforeAnalyzer()
{
    auto player = std::make_unique<DragonPlayer>();
    DragonSpectrumAnalyzer analyzer(player.get());
    QCOMPARE(analyzer.player(), player.get());

    QSignalSpy playerChangedSpy(&analyzer, &DragonSpectrumAnalyzer::playerChanged);
    QSignalSpy activeSpy(&analyzer, &DragonSpectrumAnalyzer::activeChanged);

    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);

    PlayerHelper helper(player.get());
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());
    QCOMPARE(analyzer.isActive(), true);

    player.reset();

    QCOMPARE(analyzer.player(), nullptr);
    QCOMPARE(analyzer.isActive(), false);
    QCOMPARE(playerChangedSpy.count(), 1);
    QCOMPARE(playerChangedSpy.last().at(0).value<DragonPlayer *>(), nullptr);
    QVERIFY(!activeSpy.isEmpty());
    QCOMPARE(activeSpy.last().at(0).toBool(), false);
}

void TestPlayerFft::testAnalyzerDestroyedInChangeSignals()
{
    {
        auto player = std::make_unique<DragonPlayer>();
        auto analyzer = std::make_unique<DragonSpectrumAnalyzer>(player.get());
        QPointer<DragonSpectrumAnalyzer> guard(analyzer.get());
        QObject::connect(analyzer.get(), &DragonSpectrumAnalyzer::playerChanged, analyzer.get(), [&analyzer]() {
            analyzer.reset();
        });
        player.reset();
        QVERIFY(guard.isNull());
    }

    {
        DragonPlayer player;
        auto analyzer = std::make_unique<DragonSpectrumAnalyzer>(&player);
        QPointer<DragonSpectrumAnalyzer> guard(analyzer.get());
        QObject::connect(analyzer.get(), &DragonSpectrumAnalyzer::modeChanged, analyzer.get(), [&analyzer]() {
            analyzer.reset();
        });
        analyzer->setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);
        QVERIFY(guard.isNull());
    }
}

void TestPlayerFft::testStereoChannelMode()
{
    DragonPlayer player;
    DragonSpectrumAnalyzer analyzer(&player);
    QCOMPARE(analyzer.channelMode(), DragonSpectrumAnalyzer::ChannelMode::Mono);

    QSignalSpy channelModeSpy(&analyzer, &DragonSpectrumAnalyzer::channelModeChanged);
    analyzer.setChannelMode(DragonSpectrumAnalyzer::ChannelMode::Stereo);
    QCOMPARE(analyzer.channelMode(), DragonSpectrumAnalyzer::ChannelMode::Stereo);
    QCOMPARE(channelModeSpy.count(), 1);
    QCOMPARE(channelModeSpy.at(0).at(0).value<DragonSpectrumAnalyzer::ChannelMode>(), DragonSpectrumAnalyzer::ChannelMode::Stereo);

    // Setting same value should not emit
    analyzer.setChannelMode(DragonSpectrumAnalyzer::ChannelMode::Stereo);
    QCOMPARE(channelModeSpy.count(), 1);

    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);
    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 3, 5000);

    const auto stereoFrame = fftSpy.last().at(0).value<DragonFftFrame>();
    QCOMPARE(stereoFrame.channelMode(), DragonSpectrumAnalyzer::ChannelMode::Stereo);
    QCOMPARE(stereoFrame.channels().size(), 2u);
    QVERIFY(!stereoFrame.channels()[0].isEmpty());
    QVERIFY(!stereoFrame.channels()[1].isEmpty());

    // Switch back to Mono mid-playback
    fftSpy.clear();
    analyzer.setChannelMode(DragonSpectrumAnalyzer::ChannelMode::Mono);
    QCOMPARE(channelModeSpy.count(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(std::any_of(fftSpy.begin(),
                                         fftSpy.end(),
                                         [](const QList<QVariant> &args) {
                                             return args.at(0).value<DragonFftFrame>().channelMode() == DragonSpectrumAnalyzer::ChannelMode::Mono;
                                         }),
                             5000);

    const auto monoFrame = fftSpy.last().at(0).value<DragonFftFrame>();
    QCOMPARE(monoFrame.channelMode(), DragonSpectrumAnalyzer::ChannelMode::Mono);
    QCOMPARE(monoFrame.channels().size(), 1u);

    player.stop();
}

void TestPlayerFft::testPauseFadeKeepsFftActiveWithoutStaleBurstOnResume()
{
    DragonPlayer player;
    player.setPauseFadeDuration(400ms);
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);

    Diagnostics diag(&player);
    diag.setSpectrumAnalyzer(&analyzer);

    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 5, 3000);

    fftSpy.clear();
    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QVERIFY2(analyzer.isActive(), "Analyzer must stay active while pause fade-out is still rendering");

    // Fade-out must keep producing frames and then deactivate once the stream pauses.
    QTRY_COMPARE_WITH_TIMEOUT(analyzer.isActive(), false, 5000);
    QVERIFY2(!fftSpy.isEmpty(), "FFT frames should continue during pause fade-out");
    // The FFT thread stayed running through the fade, so fftPipe must drain to 0.
    QTRY_COMPARE_WITH_TIMEOUT(diag.fftQueueSize(), std::size_t{0}, 2000);
    const auto lastFadePts = fftSpy.last().at(0).value<DragonFftFrame>().timestamp();

    // Resuming must produce fresh frames at or after the fade-out tail (no stale backlog).
    fftSpy.clear();
    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QCOMPARE(analyzer.isActive(), true);
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 3, 3000);
    for (int i = 0; i < fftSpy.size(); ++i) {
        const auto pts = fftSpy.at(i).at(0).value<DragonFftFrame>().timestamp();
        QVERIFY2(
            pts >= lastFadePts,
            qPrintable(
                u"Resumed FFT frame timestamp %1us precedes last fade-out timestamp %2us (stale fftPipe data)"_s.arg(pts.count()).arg(lastFadePts.count())));
    }

    player.stop();
}

void TestPlayerFft::testPauseFadeCancelledMidFadeKeepsFftActive()
{
    DragonPlayer player;
    player.setPauseFadeDuration(500ms);
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::BarsOnly);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());
    QCOMPARE(analyzer.isActive(), true);

    QSignalSpy activeSpy(&analyzer, &DragonSpectrumAnalyzer::activeChanged);
    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);

    player.pause();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
    QCOMPARE(analyzer.isActive(), true);

    // Wait for at least one frame rendered during the pause fade, then cancel mid-fade.
    QTRY_VERIFY_WITH_TIMEOUT(!fftSpy.isEmpty(), 2000);
    player.play();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PlayingState);
    QCOMPARE(analyzer.isActive(), true);
    QVERIFY2(activeSpy.isEmpty(), "Cancelling a pause fade mid-way must not drop analyzer.active");

    fftSpy.clear();
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 3, 3000);

    player.stop();
}

void TestPlayerFft::testStopFadeKeepsFftActiveUntilFadeEnds()
{
    DragonPlayer player;
    player.setStopFadeDuration(400ms);
    DragonSpectrumAnalyzer analyzer(&player);
    analyzer.setMode(DragonSpectrumAnalyzer::Mode::Both);

    Diagnostics diag(&player);
    diag.setSpectrumAnalyzer(&analyzer);

    QSignalSpy fftSpy(&analyzer, &DragonSpectrumAnalyzer::frameReady);

    PlayerHelper helper(&player);
    QVERIFY(helper.setSourceAndWait(u"gs-3s-2c-44100hz.ogg"_s));
    QVERIFY(helper.playAndWait());
    QTRY_VERIFY_WITH_TIMEOUT(fftSpy.size() >= 5, 3000);

    fftSpy.clear();
    player.stop();
    QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
    QVERIFY2(analyzer.isActive(), "Analyzer must stay active while stop fade-out is still rendering");

    QTRY_COMPARE_WITH_TIMEOUT(analyzer.isActive(), false, 5000);
    QVERIFY2(!fftSpy.isEmpty(), "FFT frames should continue during stop fade-out");
    QTRY_COMPARE_WITH_TIMEOUT(diag.fftQueueSize(), std::size_t{0}, 2000);
}

QTEST_MAIN(TestPlayerFft)
#include "test_player_fft.moc"
