/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * End-to-end pause-fade and stop-fade PCM capture tests using the SDL3 "disk"
 * audio driver.
 */

#include <QtCore>
#include <QtTest>

#include "helpers/fixture_generator.h"
#include "helpers/replaygain_test_utils.h"
#include "test_utils.h"

#include "player/diagnostics.h"
#include "sink/playbackpipeline.h"
#include <DragonPlayer>
#include <DragonReplayGain>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
using namespace ReplayGainTestUtils;

namespace
{
constexpr int kSampleRate = 44100;
constexpr int kChannels = 2;
constexpr int kDurationFrames = 3 * kSampleRate;
constexpr int kWindowMs = 50;
constexpr double kToneFreq = 440.0;
constexpr double kToneAmplitude = 0.8;

std::vector<float> readRawF32Le(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray data = file.readAll();
    file.close();

    const std::size_t numSamples = static_cast<std::size_t>(data.size()) / sizeof(float);
    std::vector<float> pcm(numSamples);
    if (numSamples > 0) {
        std::memcpy(pcm.data(), data.constData(), numSamples * sizeof(float));
    }
    return pcm;
}

double goertzelMagnitude(const std::vector<float> &pcm, int startFrame, int frames, double freq)
{
    const double coeff = 2.0 * std::cos(2.0 * M_PI * freq / kSampleRate);
    double s0 = 0.0;
    double s1 = 0.0;
    double s2 = 0.0;
    for (int i = 0; i < frames; ++i) {
        const double x = pcm[(startFrame + i) * kChannels];
        s0 = x + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2)) / frames;
}

std::vector<double> toneAmplitudes(const std::vector<float> &pcm, double freq)
{
    const int windowFrames = kSampleRate * kWindowMs / 1000;
    const int totalFrames = static_cast<int>(pcm.size()) / kChannels;
    std::vector<double> amplitudes;
    for (int start = 0; start + windowFrames <= totalFrames; start += windowFrames) {
        amplitudes.push_back(2.0 * goertzelMagnitude(pcm, start, windowFrames, freq));
    }
    return amplitudes;
}

bool writeTone(const QString &path, double freq, double amplitude, int frames = kDurationFrames)
{
    std::vector<float> samples(static_cast<std::size_t>(frames) * kChannels);
    for (int frame = 0; frame < frames; ++frame) {
        const double t = static_cast<double>(frame) / kSampleRate;
        const float val = static_cast<float>(std::sin(2.0 * M_PI * freq * t) * amplitude);
        samples[static_cast<std::size_t>(frame) * kChannels] = val;
        samples[static_cast<std::size_t>(frame) * kChannels + 1] = val;
    }
    return FixtureGenerator::writeFlac(path, samples, kSampleRate, kChannels, frames);
}

struct DiskCaptureEnv {
    EnvGuard env;

    explicit DiskCaptureEnv(const QString &capturePath, const QByteArray &timescale = QByteArrayLiteral("1"))
        : env{{"SDL_AUDIODRIVER", QByteArray("disk")}, {"SDL_AUDIO_DISK_OUTPUT_FILE", capturePath.toUtf8()}, {"SDL_AUDIO_DISK_TIMESCALE", timescale}}
    {
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_OUTPUT_FILE, capturePath.toUtf8().constData(), SDL_HINT_OVERRIDE);
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_TIMESCALE, timescale.constData(), SDL_HINT_OVERRIDE);
        QFile::remove(capturePath);
    }

    ~DiskCaptureEnv()
    {
        SDL_ResetHint(SDL_HINT_AUDIO_DISK_OUTPUT_FILE);
        SDL_ResetHint(SDL_HINT_AUDIO_DISK_TIMESCALE);
    }
};

void verifySmoothFadeToSilence(const std::vector<double> &amps, std::chrono::milliseconds expectedDuration)
{
    QVERIFY2(amps.size() >= 10, qPrintable(u"Too few captured windows: %1"_s.arg(amps.size())));

    // Find the last window still near the full 0.8 plateau (> 0.72)
    int lastPlateau = -1;
    for (int i = 0; i < static_cast<int>(amps.size()); ++i) {
        if (amps[i] > 0.72) {
            lastPlateau = i;
        }
    }
    QVERIFY2(lastPlateau >= 2, qPrintable(u"Expected a full-amplitude plateau before fade; lastPlateau=%1"_s.arg(lastPlateau)));

    // Find the first window after the plateau that reaches near-silence (< 0.10).
    // For stop fade, the SDL device closes immediately when the fade finishes,
    // so there may be no trailing all-zero window after the final ramp window.
    int fadeEnd = -1;
    for (int i = lastPlateau + 1; i < static_cast<int>(amps.size()); ++i) {
        if (amps[i] < 0.10) {
            fadeEnd = i;
            break;
        }
    }
    if (fadeEnd < 0 && amps.back() < 0.18) {
        fadeEnd = static_cast<int>(amps.size()) - 1;
    }
    QVERIFY2(
        fadeEnd > lastPlateau,
        qPrintable(
            u"Fade never reached near-silence after plateau window %1 (total=%2, back=%3)"_s.arg(lastPlateau).arg(amps.size()).arg(amps.back(), 0, 'f', 4)));

    // Verify monotonic decrease across the fade ramp
    for (int i = lastPlateau + 1; i <= fadeEnd; ++i) {
        QVERIFY2(amps[i] <= amps[i - 1] + 0.02,
                 qPrintable(u"Non-monotonic fade at window %1: %2 > %3"_s.arg(i).arg(amps[i], 0, 'f', 4).arg(amps[i - 1], 0, 'f', 4)));
    }

    // Verify the fade duration is in the expected ballpark (equal-power cosine
    // stays > 0.72 for the first ~28% of the fade, so the ramp from 0.72 to end
    // spans ~72% of expectedDuration, +/- 150ms for windowing).
    const int observedMs = (fadeEnd - lastPlateau) * kWindowMs;
    const int minExpectedMs = std::max(kWindowMs, static_cast<int>(expectedDuration.count() * 0.45) - 100);
    const int maxExpectedMs = static_cast<int>(expectedDuration.count() * 1.35) + 150;
    QVERIFY2(observedMs >= minExpectedMs && observedMs <= maxExpectedMs,
             qPrintable(u"Observed fade ramp %1ms outside expected [%2ms, %3ms]"_s.arg(observedMs).arg(minExpectedMs).arg(maxExpectedMs)));
}

}

class TestE2eSdlFade : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testPauseFadeRampsSmoothlyToSilence();
    void testStopFadeRampsSmoothlyToSilence();
    void testLiveReplayGainChangeDuringStopFade();
};

void TestE2eSdlFade::testPauseFadeRampsSmoothlyToSilence()
{
    const QString fixturePath = QDir::temp().filePath(u"dragon_sdl_pause_fade.flac"_s);
    const QString capturePath = QDir::temp().filePath(u"dragon_sdl_pause_fade.raw"_s);
    QVERIFY(writeTone(fixturePath, kToneFreq, kToneAmplitude));
    const auto cleanup = qScopeGuard([&]() {
        QFile::remove(fixturePath);
        QFile::remove(capturePath);
    });

    {
        DiskCaptureEnv capture(capturePath);
        DragonPlayer player;
        Diagnostics diag(&player);
        PlayerHelper helper(&player);

        player.setPauseFadeDuration(400ms);
        QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(fixturePath)));
        QVERIFY(helper.playAndWait());
        QVERIFY(waitForPipelinePrimed(diag));
        QTest::qWait(250);

        player.pause();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::PausedState);
        QTRY_VERIFY_WITH_TIMEOUT(diag.playbackPipeline()->isPaused(), 5000);
        // Let a couple of silent frames flush before stopping
        QTest::qWait(100);
        player.stop();
    }

    const auto pcm = readRawF32Le(capturePath);
    const auto amps = toneAmplitudes(pcm, kToneFreq);
    verifySmoothFadeToSilence(amps, 400ms);
}

void TestE2eSdlFade::testStopFadeRampsSmoothlyToSilence()
{
    const QString fixturePath = QDir::temp().filePath(u"dragon_sdl_stop_fade.flac"_s);
    const QString capturePath = QDir::temp().filePath(u"dragon_sdl_stop_fade.raw"_s);
    QVERIFY(writeTone(fixturePath, kToneFreq, kToneAmplitude));
    const auto cleanup = qScopeGuard([&]() {
        QFile::remove(fixturePath);
        QFile::remove(capturePath);
    });

    {
        DiskCaptureEnv capture(capturePath);
        DragonPlayer player;
        Diagnostics diag(&player);
        PlayerHelper helper(&player);

        player.setStopFadeDuration(400ms);
        QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(fixturePath)));
        QVERIFY(helper.playAndWait());
        QVERIFY(waitForPipelinePrimed(diag));
        QTest::qWait(250);

        player.stop();
        QCOMPARE(player.playbackState(), DragonPlayer::PlaybackState::StoppedState);
        QVERIFY(diag.playbackPipeline()->isCrossfading());
        QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    }

    const auto pcm = readRawF32Le(capturePath);
    const auto amps = toneAmplitudes(pcm, kToneFreq);
    verifySmoothFadeToSilence(amps, 400ms);
}

void TestE2eSdlFade::testLiveReplayGainChangeDuringStopFade()
{
    const QString fixturePath = QDir::temp().filePath(u"dragon_sdl_stop_fade_rg.flac"_s);
    const QString capturePath = QDir::temp().filePath(u"dragon_sdl_stop_fade_rg.raw"_s);
    QVERIFY(writeTone(fixturePath, kToneFreq, kToneAmplitude));
    const auto cleanup = qScopeGuard([&]() {
        QFile::remove(fixturePath);
        QFile::remove(capturePath);
    });

    {
        DiskCaptureEnv capture(capturePath);
        DragonPlayer player;
        Diagnostics diag(&player);
        PlayerHelper helper(&player);

        DragonReplayGainTags tags;
        tags.setTrackGainDb(dbForLinearGain(0.25)); // -12.04 dB -> 0.25x amplitude
        DragonSourceOptions opts;
        opts.setReplayGain(tags);

        player.replayGain()->setMode(DragonReplayGain::Mode::Off);
        player.setStopFadeDuration(1000ms);
        QVERIFY(helper.setSourceAndWait(QUrl::fromLocalFile(fixturePath), opts));
        QVERIFY(helper.playAndWait());
        QVERIFY(waitForPipelinePrimed(diag));
        QTest::qWait(250);

        // Start a 1000ms stop fade, then immediately toggle ReplayGain Track mode on.
        player.stop();
        QVERIFY(diag.playbackPipeline()->isCrossfading());
        QTest::qWait(100);
        player.replayGain()->setMode(DragonReplayGain::Mode::Track);

        QTRY_VERIFY_WITH_TIMEOUT(!diag.playbackPipeline()->isCrossfading(), 5000);
    }

    const auto pcm = readRawF32Le(capturePath);
    const auto amps = toneAmplitudes(pcm, kToneFreq);

    // Find the last window at the unscaled 0.8 plateau (> 0.72)
    int lastPlateau = -1;
    for (int i = 0; i < static_cast<int>(amps.size()); ++i) {
        if (amps[i] > 0.72) {
            lastPlateau = i;
        }
    }
    QVERIFY2(lastPlateau >= 2, qPrintable(u"Expected unscaled plateau before stop+ReplayGain; lastPlateau=%1"_s.arg(lastPlateau)));

    // Within 250ms (5 windows) after leaving the plateau, ReplayGain (0.25x) must
    // pull the fading track's amplitude down below 0.25 (whereas an unscaled 1000ms
    // cosine fade at 350ms would still be ~0.68).
    const int checkIdx = lastPlateau + 5;
    QVERIFY2(checkIdx < static_cast<int>(amps.size()), qPrintable(u"Captured too few windows after plateau: %1"_s.arg(amps.size())));
    QVERIFY2(amps[checkIdx] < 0.25,
             qPrintable(u"Expected live ReplayGain to attenuate fading track below 0.25 at window %1, got %2"_s.arg(checkIdx).arg(amps[checkIdx], 0, 'f', 4)));
}

QTEST_MAIN(TestE2eSdlFade)
#include "test_e2e_sdl_fade.moc"
