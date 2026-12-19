/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <QtTest>

#include <DragonPlayer>
#include <DragonReplayGain>
#include <DragonReplayGainTags>

#include "helpers/replaygain_test_utils.h"
#include "voice/replaygain.h"

#include <cmath>
#include <limits>

using namespace ReplayGainTestUtils;

class TestReplayGain : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testOffMode();
    void testTrackMode();
    void testAlbumMode();
    void testPreampAndFallback();
    void testClippingPrevention();
    void testExtremeGainClamping();
    void testDragonReplayGainControllerPropertiesAndSignals();
};

void TestReplayGain::testOffMode()
{
    DragonReplayGainTags tags;
    tags.setTrackGainDb(-10.0);
    tags.setTrackPeak(1.2);
    tags.setAlbumGainDb(-8.0);
    tags.setAlbumPeak(1.3);

    ReplayGain::Settings settings;
    settings.mode = DragonReplayGain::Mode::Off;
    settings.preampDb = 6.0;
    settings.fallbackGainDb = -6.0;
    settings.preventClipping = true;

    QCOMPARE(ReplayGain::computeLinearGain(tags, settings), 1.0f);
}

void TestReplayGain::testTrackMode()
{
    // Negative gain (-6.0206 dB ~= 0.5)
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(0.5));
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }

    // Positive gain (+6.0206 dB ~= 2.0)
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(2.0));
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 2.0f) < 1e-5f);
    }

    // Fallback to albumGainDb when trackGainDb is absent
    {
        DragonReplayGainTags tags;
        tags.setAlbumGainDb(dbForLinearGain(0.5));
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.fallbackGainDb = -12.0;
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }

    // Fallback to fallbackGainDb when both track and album tags are absent
    {
        DragonReplayGainTags tags;
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.fallbackGainDb = dbForLinearGain(0.5);
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }
}

void TestReplayGain::testAlbumMode()
{
    // Prefers albumGainDb + albumPeak
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(-12.0);
        tags.setTrackPeak(0.5);
        tags.setAlbumGainDb(dbForLinearGain(2.0));
        tags.setAlbumPeak(0.8);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Album;
        settings.preventClipping = true;
        // 2.0 * 0.8 = 1.6 > 1.0 -> capped to 1.0 / 0.8 = 1.25
        const float expectedGain = peakCappedGain(2.0, 0.8);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-5f);
    }

    // Falls back to trackPeak if albumPeak is absent
    {
        DragonReplayGainTags tags;
        tags.setAlbumGainDb(dbForLinearGain(2.0));
        tags.setTrackPeak(0.8);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Album;
        settings.preventClipping = true;
        const float expectedGain = peakCappedGain(2.0, 0.8);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-5f);
    }

    // Falls back to trackGainDb + trackPeak if albumGainDb is absent
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(2.0));
        tags.setTrackPeak(0.8);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Album;
        settings.preventClipping = true;
        const float expectedGain = peakCappedGain(2.0, 0.8);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-5f);
    }

    // Falls back to fallbackGainDb when both absent
    {
        DragonReplayGainTags tags;
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Album;
        settings.fallbackGainDb = dbForLinearGain(0.5);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }
}

void TestReplayGain::testPreampAndFallback()
{
    // Preamp applied to tagged track
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(0.25));
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preampDb = dbForLinearGain(2.0);
        settings.preventClipping = false;
        // Total = -6.0206 dB ~= 0.5
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }

    // Preamp is NOT added on top of fallback gain for untagged tracks
    {
        DragonReplayGainTags tags;
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preampDb = 6.0;
        settings.fallbackGainDb = dbForLinearGain(0.5);
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }
}

void TestReplayGain::testClippingPrevention()
{
    // gain = +6 dB (~2.0), peak = 0.8 -> projectedPeak = 1.6 > 1.0 -> 1.0 / 0.8 = 1.25
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(2.0));
        tags.setTrackPeak(0.8);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = true;
        const float expectedGain = peakCappedGain(2.0, 0.8);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-5f);
    }

    // gain = 0 dB, peak = 1.05 (lossy overshoot) -> 1.0 / 1.05
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(0.0);
        tags.setTrackPeak(1.05);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = true;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - (1.0f / 1.05f)) < 1e-5f);
    }

    // gain = -6 dB, peak = 1.0 -> projectedPeak = 0.5 <= 1.0 -> untouched
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(0.5));
        tags.setTrackPeak(1.0);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = true;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 0.5f) < 1e-5f);
    }

    // peak = 0.0 (silent track) -> no NaN/Inf, untouched
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(2.0));
        tags.setTrackPeak(0.0);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = true;
        const float gain = ReplayGain::computeLinearGain(tags, settings);
        QVERIFY(std::isfinite(gain));
        QVERIFY(std::abs(gain - 2.0f) < 1e-5f);
    }

    // preventClipping = false -> linearGain not capped by peak
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(2.0));
        tags.setTrackPeak(0.8);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = false;
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - 2.0f) < 1e-5f);
    }
}

void TestReplayGain::testExtremeGainClamping()
{
    // +100 dB clamped to +60 dB (1000.0)
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(100.0);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = false;
        const float expectedGain = std::pow(10.0f, ReplayGain::kMaxGainDb / 20.0f);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-2f);
    }

    // -100 dB clamped to -60 dB (0.001)
    {
        DragonReplayGainTags tags;
        tags.setTrackGainDb(-100.0);
        ReplayGain::Settings settings;
        settings.mode = DragonReplayGain::Mode::Track;
        settings.preventClipping = false;
        const float expectedGain = std::pow(10.0f, ReplayGain::kMinGainDb / 20.0f);
        QVERIFY(std::abs(ReplayGain::computeLinearGain(tags, settings) - expectedGain) < 1e-6f);
    }
}

void TestReplayGain::testDragonReplayGainControllerPropertiesAndSignals()
{
    DragonPlayer player(DragonAudioOutput::Backend::Null);
    auto *rg = player.replayGain();
    QVERIFY(rg != nullptr);

    QCOMPARE(rg->mode(), DragonReplayGain::Mode::Off);
    QCOMPARE(rg->preampDb(), 0.0);
    QCOMPARE(rg->fallbackGainDb(), 0.0);
    QCOMPARE(rg->preventClipping(), true);

    QSignalSpy modeSpy(rg, &DragonReplayGain::modeChanged);
    QSignalSpy preampSpy(rg, &DragonReplayGain::preampDbChanged);
    QSignalSpy fallbackSpy(rg, &DragonReplayGain::fallbackGainDbChanged);
    QSignalSpy clippingSpy(rg, &DragonReplayGain::preventClippingChanged);

    rg->setMode(DragonReplayGain::Mode::Album);
    rg->setMode(DragonReplayGain::Mode::Album); // no-op
    QCOMPARE(modeSpy.count(), 1);
    QCOMPARE(rg->mode(), DragonReplayGain::Mode::Album);

    rg->setPreampDb(2.5);
    rg->setPreampDb(2.5); // no-op
    QCOMPARE(preampSpy.count(), 1);
    QCOMPARE(rg->preampDb(), 2.5);

    // Non-finite values sanitize to 0.0
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    rg->setPreampDb(nan);
    QCOMPARE(rg->preampDb(), 0.0);
    QCOMPARE(preampSpy.count(), 2);
    rg->setPreampDb(inf);
    QCOMPARE(rg->preampDb(), 0.0);
    QCOMPARE(preampSpy.count(), 2);

    rg->setFallbackGainDb(-3.0);
    QCOMPARE(fallbackSpy.count(), 1);
    QCOMPARE(rg->fallbackGainDb(), -3.0);
    rg->setFallbackGainDb(-inf);
    QCOMPARE(rg->fallbackGainDb(), 0.0);
    QCOMPARE(fallbackSpy.count(), 2);

    rg->setPreventClipping(false);
    rg->setPreventClipping(false); // no-op
    QCOMPARE(clippingSpy.count(), 1);
    QCOMPARE(rg->preventClipping(), false);
}

QTEST_GUILESS_MAIN(TestReplayGain)
#include "test_replaygain.moc"
