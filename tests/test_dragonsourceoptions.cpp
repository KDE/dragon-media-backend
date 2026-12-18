/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <QtTest>

#include <DragonReplayGainTags>
#include <DragonSourceOptions>

#include <chrono>
#include <limits>

using namespace std::chrono_literals;

class TestDragonSourceOptions : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testDefaultConstruction();
    void testSetCrossfadeDuration();
    void testCrossfadeClamping();
    void testReplayGainTagsSettersAndGetters();
    void testReplayGainTagsSanitization();
    void testCopyOnWriteDetach();
    void testEquality();
};

void TestDragonSourceOptions::testDefaultConstruction()
{
    const DragonSourceOptions options;
    QCOMPARE(options.crossfadeDuration(), 0ms);
    QVERIFY(options.replayGain().isEmpty());
    QVERIFY(!options.replayGain().trackGainDb().has_value());
    QVERIFY(!options.replayGain().trackPeak().has_value());
    QVERIFY(!options.replayGain().albumGainDb().has_value());
    QVERIFY(!options.replayGain().albumPeak().has_value());
}

void TestDragonSourceOptions::testSetCrossfadeDuration()
{
    DragonSourceOptions options;
    options.setCrossfadeDuration(2s);
    QCOMPARE(options.crossfadeDuration(), 2000ms);
}

void TestDragonSourceOptions::testCrossfadeClamping()
{
    DragonSourceOptions options;
    options.setCrossfadeDuration(-500ms);
    QCOMPARE(options.crossfadeDuration(), 0ms);

    options.setCrossfadeDuration(DragonSourceOptions::MAX_CROSSFADE_DURATION);
    QCOMPARE(options.crossfadeDuration(), 65535ms);

    options.setCrossfadeDuration(100000ms);
    QCOMPARE(options.crossfadeDuration(), DragonSourceOptions::MAX_CROSSFADE_DURATION);
}

void TestDragonSourceOptions::testReplayGainTagsSettersAndGetters()
{
    DragonReplayGainTags tags;
    QVERIFY(tags.isEmpty());

    tags.setTrackGainDb(-7.42);
    tags.setTrackPeak(0.988553);
    tags.setAlbumGainDb(-6.80);
    tags.setAlbumPeak(1.0);
    QVERIFY(!tags.isEmpty());

    DragonSourceOptions options;
    options.setReplayGain(tags);

    const DragonReplayGainTags got = options.replayGain();
    QVERIFY(!got.isEmpty());
    QVERIFY(got.trackGainDb().has_value());
    QCOMPARE(*got.trackGainDb(), -7.42);
    QVERIFY(got.trackPeak().has_value());
    QCOMPARE(*got.trackPeak(), 0.988553);
    QVERIFY(got.albumGainDb().has_value());
    QCOMPARE(*got.albumGainDb(), -6.80);
    QVERIFY(got.albumPeak().has_value());
    QCOMPARE(*got.albumPeak(), 1.0);

    // Clearing back to std::nullopt
    tags.setTrackGainDb(std::nullopt);
    tags.setTrackPeak(std::nullopt);
    tags.setAlbumGainDb(std::nullopt);
    tags.setAlbumPeak(std::nullopt);
    QVERIFY(tags.isEmpty());
    QVERIFY(!tags.trackGainDb().has_value());
    QVERIFY(!tags.trackPeak().has_value());
    QVERIFY(!tags.albumGainDb().has_value());
    QVERIFY(!tags.albumPeak().has_value());
}

void TestDragonSourceOptions::testReplayGainTagsSanitization()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    DragonReplayGainTags tags;

    tags.setTrackGainDb(nan);
    QVERIFY(!tags.trackGainDb().has_value());
    tags.setTrackGainDb(inf);
    QVERIFY(!tags.trackGainDb().has_value());
    tags.setTrackGainDb(-inf);
    QVERIFY(!tags.trackGainDb().has_value());

    tags.setAlbumGainDb(nan);
    QVERIFY(!tags.albumGainDb().has_value());
    tags.setAlbumGainDb(inf);
    QVERIFY(!tags.albumGainDb().has_value());
    tags.setAlbumGainDb(-inf);
    QVERIFY(!tags.albumGainDb().has_value());

    tags.setTrackPeak(nan);
    QVERIFY(!tags.trackPeak().has_value());
    tags.setTrackPeak(inf);
    QVERIFY(!tags.trackPeak().has_value());
    tags.setTrackPeak(-0.01);
    QVERIFY(!tags.trackPeak().has_value());
    tags.setTrackPeak(0.0);
    QVERIFY(tags.trackPeak().has_value());
    QCOMPARE(*tags.trackPeak(), 0.0);

    tags.setAlbumPeak(nan);
    QVERIFY(!tags.albumPeak().has_value());
    tags.setAlbumPeak(-inf);
    QVERIFY(!tags.albumPeak().has_value());
    tags.setAlbumPeak(-1.0);
    QVERIFY(!tags.albumPeak().has_value());
    tags.setAlbumPeak(0.0);
    QVERIFY(tags.albumPeak().has_value());
    QCOMPARE(*tags.albumPeak(), 0.0);
}

void TestDragonSourceOptions::testCopyOnWriteDetach()
{
    DragonReplayGainTags originalTags;
    originalTags.setTrackGainDb(-5.0);
    originalTags.setTrackPeak(0.9);
    originalTags.setAlbumGainDb(-4.0);
    originalTags.setAlbumPeak(0.95);

    auto checkTagsDetach = [&](auto mutate) {
        DragonReplayGainTags copy = originalTags;
        QCOMPARE(copy, originalTags);
        mutate(copy);
        QVERIFY(copy != originalTags);
        QCOMPARE(originalTags.trackGainDb(), std::optional<double>{-5.0});
        QCOMPARE(originalTags.trackPeak(), std::optional<double>{0.9});
        QCOMPARE(originalTags.albumGainDb(), std::optional<double>{-4.0});
        QCOMPARE(originalTags.albumPeak(), std::optional<double>{0.95});
    };

    checkTagsDetach([](DragonReplayGainTags &c) {
        c.setTrackGainDb(-3.0);
    });
    checkTagsDetach([](DragonReplayGainTags &c) {
        c.setTrackPeak(0.8);
    });
    checkTagsDetach([](DragonReplayGainTags &c) {
        c.setAlbumGainDb(-2.0);
    });
    checkTagsDetach([](DragonReplayGainTags &c) {
        c.setAlbumPeak(0.85);
    });

    DragonSourceOptions original;
    original.setCrossfadeDuration(1500ms);
    original.setReplayGain(originalTags);

    DragonSourceOptions copy = original;
    QCOMPARE(copy, original);
    copy.setCrossfadeDuration(500ms);
    QVERIFY(copy != original);
    QCOMPARE(original.crossfadeDuration(), 1500ms);

    DragonSourceOptions copy2 = original;
    DragonReplayGainTags modifiedTags = originalTags;
    modifiedTags.setTrackGainDb(-1.0);
    copy2.setReplayGain(modifiedTags);
    QVERIFY(copy2 != original);
    QCOMPARE(original.replayGain(), originalTags);
}

void TestDragonSourceOptions::testEquality()
{
    DragonReplayGainTags tagsA;
    tagsA.setTrackGainDb(-6.0);
    tagsA.setTrackPeak(0.95);

    DragonSourceOptions a;
    a.setCrossfadeDuration(1s);
    a.setReplayGain(tagsA);

    DragonReplayGainTags tagsB;
    tagsB.setTrackGainDb(-6.0);
    tagsB.setTrackPeak(0.95);

    DragonSourceOptions b;
    b.setCrossfadeDuration(1000ms);
    b.setReplayGain(tagsB);

    QCOMPARE(a, b);
    QVERIFY(!(a != b));

    DragonSourceOptions c = a;
    tagsB.setAlbumGainDb(-4.0);
    c.setReplayGain(tagsB);
    QVERIFY(a != c);
}

QTEST_GUILESS_MAIN(TestDragonSourceOptions)
#include "test_dragonsourceoptions.moc"
