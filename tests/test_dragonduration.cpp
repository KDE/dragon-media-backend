/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * Unit tests for DragonDuration and its use as the DragonPlayer property
 * serialization type.
 */

#include <QtTest>

#include "logging_timestamp_init.h"

#include "player/dragonduration.h"
#include <DragonPlayer>

#include <QSignalSpy>
#include <QVariant>

#include <chrono>
#include <limits>
#include <optional>

using namespace std::chrono_literals;

class TestDragonDuration : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testOptionalAdapterBasics();
    void testOptionalAdapterFormatted();
    void testOptionalAdapterSecondsRounding();

    void testKnownAdapterBasics();
    void testKnownAdapterFormatted();
    void testKnownAdapterSecondsRounding();

    void testConverters();

    void testPlayerPropertyRead();
    void testPlayerPropertyWrite();
    void testPlayerDurationPropertyInvalidWithoutSource();
};

void TestDragonDuration::testOptionalAdapterBasics()
{
    DragonDuration duration;
    QVERIFY(!duration.isValid());
    QCOMPARE(duration.toMilliseconds(), qint64(0));
    QCOMPARE(duration.toSeconds(), qreal(0.0));
    QCOMPARE(duration.formatted(), QStringLiteral("--:--"));

    const DragonDuration fromMs{221'000};
    QVERIFY(fromMs.isValid());
    QCOMPARE(fromMs.toMilliseconds(), qint64(221'000));
    QCOMPARE(fromMs.toSeconds(), qreal(221.0));

    duration.setMilliseconds(5'000);
    QVERIFY(duration.isValid());
    QCOMPARE(duration.toMilliseconds(), qint64(5'000));
}

void TestDragonDuration::testOptionalAdapterFormatted()
{
    QCOMPARE(DragonDuration{}.formatted(), QStringLiteral("--:--"));
    QCOMPARE(DragonDuration{0}.formatted(), QStringLiteral("0:00"));
    QCOMPARE(DragonDuration{5'000}.formatted(), QStringLiteral("0:05"));
    QCOMPARE(DragonDuration{221'000}.formatted(), QStringLiteral("3:41"));
    QCOMPARE(DragonDuration{3'661'000}.formatted(), QStringLiteral("1:01:01"));
    QCOMPARE(DragonDuration{-500}.formatted(), QStringLiteral("--:--"));
}

// 1.14 * 1000.0 evaluates to 1139.9999999999998 in binary floating point,
// so a truncating duration_cast reports 1139 instead of 1140.
void TestDragonDuration::testOptionalAdapterSecondsRounding()
{
    DragonDuration duration;
    duration.setSeconds(1.14);
    QCOMPARE(duration.toMilliseconds(), qint64(1140));

    duration.setSeconds(-1.14);
    QCOMPARE(duration.toMilliseconds(), qint64(-1140));

    duration.setSeconds(std::numeric_limits<qreal>::quiet_NaN());
    QVERIFY(!duration.isValid());
    QCOMPARE(duration.toMilliseconds(), qint64(0));
}

void TestDragonDuration::testKnownAdapterBasics()
{
    const DragonKnownDuration duration;
    QCOMPARE(duration.toMilliseconds(), qint64(0));
    QVERIFY(duration.isValid());

    const DragonKnownDuration fromMs{5'000};
    QCOMPARE(fromMs.toMilliseconds(), qint64(5'000));
    QCOMPARE(fromMs.toSeconds(), qreal(5.0));
}

void TestDragonDuration::testKnownAdapterFormatted()
{
    QCOMPARE(DragonKnownDuration{}.formatted(), QStringLiteral("0:00"));
    QCOMPARE(DragonKnownDuration{5'000}.formatted(), QStringLiteral("0:05"));
    QCOMPARE(DragonKnownDuration{221'000}.formatted(), QStringLiteral("3:41"));
    QCOMPARE(DragonKnownDuration{3'661'000}.formatted(), QStringLiteral("1:01:01"));
    QCOMPARE(DragonKnownDuration{-500}.formatted(), QStringLiteral("--:--"));
}

void TestDragonDuration::testKnownAdapterSecondsRounding()
{
    DragonKnownDuration duration;
    duration.setSeconds(1.14);
    QCOMPARE(duration.toMilliseconds(), qint64(1140));

    duration.setSeconds(std::numeric_limits<qreal>::quiet_NaN());
    QVERIFY(duration.isValid());
    QCOMPARE(duration.toMilliseconds(), qint64(0));
}

void TestDragonDuration::testConverters()
{
    DragonDuration::registerMetaTypeConverters();

    const QVariant fromOptional = QVariant::fromValue(std::optional<std::chrono::milliseconds>{250ms});
    QCOMPARE(fromOptional.value<std::chrono::milliseconds>(), 250ms);

    const QVariant emptyOptional = QVariant::fromValue(std::optional<std::chrono::milliseconds>{});
    QCOMPARE(emptyOptional.value<std::chrono::milliseconds>(), 0ms);

    const QVariant fromMs = QVariant::fromValue(std::chrono::milliseconds{250ms});
    QCOMPARE(fromMs.value<std::optional<std::chrono::milliseconds>>(), std::optional<std::chrono::milliseconds>{250ms});
}

void TestDragonDuration::testPlayerPropertyRead()
{
    DragonPlayer player;
    const QVariant value = player.property("prefinishMark");
    QVERIFY(value.isValid());
    QCOMPARE(value.metaType(), QMetaType::fromType<std::chrono::milliseconds>());
    QCOMPARE(value.value<std::chrono::milliseconds>(), 2000ms);

    const QVariant position = player.property("position");
    QVERIFY(position.isValid());
    QCOMPARE(position.value<std::chrono::milliseconds>(), 0ms);

    QVERIFY(QMetaType::fromType<DragonDuration>().flags() & QMetaType::IsGadget);
    QVERIFY(QMetaType::fromType<DragonKnownDuration>().flags() & QMetaType::IsGadget);
}

void TestDragonDuration::testPlayerPropertyWrite()
{
    DragonPlayer player;
    QSignalSpy spy(&player, &DragonPlayer::prefinishMarkChanged);

    const bool written = player.setProperty("prefinishMark", QVariant::fromValue(std::optional<std::chrono::milliseconds>{250ms}));
    QVERIFY(written);
    QCOMPARE(player.prefinishMark(), 250ms);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).value<std::chrono::milliseconds>(), 250ms);

    // Setting the same value again must not re-notify.
    QVERIFY(player.setProperty("prefinishMark", QVariant::fromValue(std::optional<std::chrono::milliseconds>{250ms})));
    QCOMPARE(spy.count(), 1);

    // A plain chrono value writes through as well.
    QVERIFY(player.setProperty("prefinishMark", QVariant::fromValue(std::chrono::milliseconds{400ms})));
    QCOMPARE(player.prefinishMark(), 400ms);
    QCOMPARE(spy.count(), 2);
}

void TestDragonDuration::testPlayerDurationPropertyInvalidWithoutSource()
{
    DragonPlayer player;
    const QVariant duration = player.property("duration");
    QVERIFY(duration.isValid());
    QCOMPARE(duration.metaType(), QMetaType::fromType<std::optional<std::chrono::milliseconds>>());
    QVERIFY(!duration.value<std::optional<std::chrono::milliseconds>>().has_value());
}

QTEST_MAIN(TestDragonDuration)
#include "test_dragonduration.moc"
