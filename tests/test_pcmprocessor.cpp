/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <QtTest>

#include "voice/pcmprocessor.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

class TestPcmProcessor : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testUnityGainBitExact();
    void testNonUnityScalingMultiChannel();
    void testResetAndSanitization();
};

void TestPcmProcessor::testUnityGainBitExact()
{
    PcmProcessor proc;
    QCOMPARE(proc.replayGain(), 1.0f);

    const std::array<float, 6> original{-1.0f, -0.33333334f, 0.0f, 0.1234567f, 0.5f, 1.0f};
    std::array<float, 6> buffer = original;
    proc.render(buffer, 44100, 2);

    QCOMPARE(buffer, original);
}

void TestPcmProcessor::testNonUnityScalingMultiChannel()
{
    PcmProcessor proc;

    for (const int channels : {1, 2, 6}) {
        std::vector<float> buffer(static_cast<std::size_t>(channels) * 16);
        for (std::size_t i = 0; i < buffer.size(); ++i) {
            buffer[i] = static_cast<float>(i) * 0.05f - 0.5f;
        }
        const std::vector<float> original = buffer;

        proc.setReplayGain(0.5f);
        proc.render(buffer, 48000, channels);
        for (std::size_t i = 0; i < buffer.size(); ++i) {
            QVERIFY(std::abs(buffer[i] - original[i] * 0.5f) < 1e-6f);
        }

        buffer = original;
        proc.setReplayGain(1.5f);
        proc.render(buffer, 48000, channels);
        for (std::size_t i = 0; i < buffer.size(); ++i) {
            QVERIFY(std::abs(buffer[i] - original[i] * 1.5f) < 1e-6f);
        }
    }
}

void TestPcmProcessor::testResetAndSanitization()
{
    PcmProcessor proc;
    proc.setReplayGain(0.25f);
    QCOMPARE(proc.replayGain(), 0.25f);

    proc.reset();
    QCOMPARE(proc.replayGain(), 1.0f);

    proc.setReplayGain(std::numeric_limits<float>::quiet_NaN());
    QCOMPARE(proc.replayGain(), 1.0f);
    proc.setReplayGain(std::numeric_limits<float>::infinity());
    QCOMPARE(proc.replayGain(), 1.0f);
    proc.setReplayGain(-0.5f);
    QCOMPARE(proc.replayGain(), 1.0f);
}

QTEST_GUILESS_MAIN(TestPcmProcessor)
#include "test_pcmprocessor.moc"
