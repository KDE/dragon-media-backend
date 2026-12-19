/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 *
 * End-to-end ReplayGain 2.0 tests using the SDL3 "disk" audio driver.
 *
 * The real SDL sink renders every voice into a PCM file, so the gain that
 * reaches the audio device can be measured per 50 ms window.
 */

#include <QtCore>
#include <QtTest>

#include "helpers/fixture_generator.h"
#include "helpers/replaygain_test_utils.h"
#include "test_utils.h"

#include "player/diagnostics.h"
#include <DragonPlayer>
#include <DragonReplayGain>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <optional>
#include <vector>

using namespace Qt::StringLiterals;
using namespace ReplayGainTestUtils;

namespace
{
constexpr int kSampleRate = 44100;
constexpr int kChannels = 2;
constexpr int kDurationFrames = 132300;
constexpr int kWindowMs = 50;
constexpr int kMinPlateauWindows = 3;
constexpr double kToneAmplitude = 0.8;
std::vector<float> readRawF32Le(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    const QByteArray data = file.readAll();
    file.close();

    const size_t numSamples = static_cast<size_t>(data.size()) / sizeof(float);
    std::vector<float> pcm(numSamples);
    if (numSamples > 0) {
        std::memcpy(pcm.data(), data.constData(), numSamples * sizeof(float));
    }
    return pcm;
}

double goertzelMagnitude(const std::vector<float> &pcm, int startFrame, int frames, double freq)
{
    const double coeff = 2.0 * std::cos(2.0 * M_PI * freq / kSampleRate);
    double s0 = 0.0, s1 = 0.0, s2 = 0.0;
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

QString describe(const std::vector<double> &amplitudes)
{
    if (amplitudes.empty()) {
        return u"no windows"_s;
    }
    const auto [low, high] = std::ranges::minmax(amplitudes);
    return u"windows=%1 min=%2 max=%3"_s.arg(amplitudes.size()).arg(low, 0, 'f', 4).arg(high, 0, 'f', 4);
}

struct PlateauSearch {
    std::optional<QString> error;
    int firstRunStart = -1;
    int lastRunEnd = -1;
};

PlateauSearch findPlateaus(const std::vector<double> &amplitudes, std::initializer_list<double> expected, bool holdToEnd = true)
{
    PlateauSearch result;
    const int windowCount = static_cast<int>(amplitudes.size());
    int cursor = 0;
    for (const double target : expected) {
        const auto matches = [target](double amplitude) {
            return std::abs(amplitude - target) <= 0.05 * target + 0.005;
        };
        int runStart = -1;
        for (int w = cursor; w + kMinPlateauWindows <= windowCount; ++w) {
            if (std::ranges::all_of(amplitudes.begin() + w, amplitudes.begin() + w + kMinPlateauWindows, matches)) {
                runStart = w;
                break;
            }
        }
        if (runStart < 0) {
            result.error = u"No %1-window run at amplitude %2 (%3)"_s.arg(kMinPlateauWindows).arg(target, 0, 'f', 4).arg(describe(amplitudes));
            return result;
        }
        int runEnd = runStart + kMinPlateauWindows - 1;
        while (runEnd + 1 < windowCount && matches(amplitudes[runEnd + 1])) {
            ++runEnd;
        }
        if (result.firstRunStart < 0) {
            result.firstRunStart = runStart;
        }
        result.lastRunEnd = runEnd;
        cursor = runEnd + 1;
    }
    if (holdToEnd && result.lastRunEnd < windowCount - 1 - 2) {
        result.error =
            u"Last plateau ended at window %1 of %2 instead of holding to the end (%3)"_s.arg(result.lastRunEnd).arg(windowCount - 1).arg(describe(amplitudes));
    }
    return result;
}

void trimTrailingSilence(std::vector<double> &amplitudes)
{
    while (!amplitudes.empty() && amplitudes.back() < 1e-3) {
        amplitudes.pop_back();
    }
}

int firstWindowAbove(const std::vector<double> &amplitudes, double threshold)
{
    const auto it = std::ranges::find_if(amplitudes, [threshold](double amplitude) {
        return amplitude > threshold;
    });
    return it == amplitudes.end() ? -1 : static_cast<int>(it - amplitudes.begin());
}

int lastWindowAbove(const std::vector<double> &amplitudes, double threshold)
{
    for (int w = static_cast<int>(amplitudes.size()) - 1; w >= 0; --w) {
        if (amplitudes[w] > threshold) {
            return w;
        }
    }
    return -1;
}

bool writeTone(const QString &path, double freq, double amplitude, int frames = kDurationFrames)
{
    std::vector<float> samples(static_cast<size_t>(frames) * kChannels);
    for (int frame = 0; frame < frames; ++frame) {
        const double t = static_cast<double>(frame) / kSampleRate;
        const float val = static_cast<float>(std::sin(2.0 * M_PI * freq * t) * amplitude);
        samples[static_cast<size_t>(frame) * kChannels] = val;
        samples[static_cast<size_t>(frame) * kChannels + 1] = val;
    }
    return FixtureGenerator::writeFlac(path, samples, kSampleRate, kChannels, frames);
}

struct FixtureGuard {
    QString path;
    ~FixtureGuard()
    {
        QFile::remove(path);
    }
};

struct DiskCaptureEnv {
    EnvGuard env;

    explicit DiskCaptureEnv(const QString &capturePath, const QByteArray &timescale = QByteArrayLiteral("1"))
        : env{{"SDL_AUDIODRIVER", QByteArray("disk")}, {"SDL_AUDIO_DISK_OUTPUT_FILE", capturePath.toUtf8()}, {"SDL_AUDIO_DISK_TIMESCALE", timescale}}
    {
        // SDL caches env-derived hints at SDL_Init and lets the environment
        // outrank normal SDL_SetHint calls, so override the live hint too.
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DISK_TIMESCALE, timescale.constData(), SDL_HINT_OVERRIDE);
        QFile::remove(capturePath);
    }

    ~DiskCaptureEnv()
    {
        SDL_ResetHint(SDL_HINT_AUDIO_DISK_TIMESCALE);
    }
};

DragonReplayGainTags trackTags(double gainDb, std::optional<double> peak = std::nullopt)
{
    DragonReplayGainTags tags;
    tags.setTrackGainDb(gainDb);
    if (peak) {
        tags.setTrackPeak(*peak);
    }
    return tags;
}

struct LiveRun {
    QString error;
    std::vector<float> pcm;
    float volume = 0.0f;
};

LiveRun runWithLiveChanges(const QString &capturePath,
                           const QString &fixturePath,
                           const DragonSourceOptions &options,
                           const std::function<void(DragonReplayGain *)> &configure,
                           const std::function<void(DragonReplayGain *)> &applyChanges,
                           const QByteArray &timescale = QByteArrayLiteral("1"),
                           int minCaptureFrames = 2 * kSampleRate)
{
    LiveRun run;
    DiskCaptureEnv capture(capturePath, timescale);

    DragonPlayer player;
    Diagnostics diagnostics(&player);
    PlayerHelper helper(&player);

    configure(player.replayGain());

    if (!helper.setSourceAndWait(QUrl::fromLocalFile(fixturePath), options)) {
        run.error = u"Track failed to load"_s;
        return run;
    }
    if (!helper.playAndWait()) {
        run.error = u"Track failed to start playing"_s;
        return run;
    }
    const bool primed = timescale == QByteArrayLiteral("0") ? QTest::qWaitFor(
                                                                  [&]() {
                                                                      return diagnostics.audioSamplesRead() > 0;
                                                                  },
                                                                  5000)
                                                            : waitForPipelinePrimed(diagnostics);
    if (!primed) {
        run.error = u"Pipeline did not start delivering audio"_s;
        return run;
    }

    applyChanges(player.replayGain());
    run.volume = player.audioOutput()->volume();

    if (!helper.waitForEndOfMedia(30000)) {
        run.error = u"Track did not reach EndOfMedia"_s;
        return run;
    }
    if (!helper.waitForState(DragonPlayer::PlaybackState::StoppedState, 10000)) {
        run.error = u"Player did not stop after the track finished"_s;
        return run;
    }
    player.stop();
    run.pcm = readRawF32Le(capturePath);
    if (run.pcm.size() < static_cast<size_t>(minCaptureFrames) * kChannels) {
        run.error = u"Capture too short: %1 samples"_s.arg(run.pcm.size());
    }
    return run;
}
} // namespace

class TestSdlReplayGain : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();

    void testTrackGainScalesDeviceOutput();
    void testClippingPreventionLiveToggle();
    void testModeSwitchAndPreampTakeEffectLive();
    void testUntaggedTrackUsesFallbackGain();
    void testGaplessTrackChangeAppliesNextTrackGain();
    void testCrossfadeBetweenDifferentGains();

private:
    EnvGuard m_envGuard{
        {"DRAGON_AUDIO_SINK", QByteArray("dragonsdlaudiosink")},
        {"SDL_AUDIODRIVER", qgetenv("SDL_AUDIODRIVER")},
        {"SDL_AUDIO_DISK_OUTPUT_FILE", qgetenv("SDL_AUDIO_DISK_OUTPUT_FILE")},
        {"SDL_AUDIO_DISK_TIMESCALE", qgetenv("SDL_AUDIO_DISK_TIMESCALE")},
    };
    QString m_pcmCapturePath;
};

void TestSdlReplayGain::initTestCase()
{
    m_pcmCapturePath = QDir::tempPath() + u"/dragon-replaygain-test-capture.raw"_s;
}

void TestSdlReplayGain::cleanupTestCase()
{
    QFile::remove(m_pcmCapturePath);
}

void TestSdlReplayGain::testTrackGainScalesDeviceOutput()
{
    const QString path = QDir::tempPath() + u"/dragon-replaygain-track.flac"_s;
    FixtureGuard guard{path};
    QVERIFY(writeTone(path, 440.0, kToneAmplitude));

    DragonSourceOptions options;
    options.setReplayGain(trackTags(dbForLinearGain(0.5), 0.8));

    const auto run = runWithLiveChanges(
        m_pcmCapturePath,
        path,
        options,
        [](DragonReplayGain *replayGain) {
            replayGain->setMode(DragonReplayGain::Mode::Track);
        },
        [](DragonReplayGain *) { },
        QByteArrayLiteral("0.25"));
    QVERIFY2(run.error.isNull(), qPrintable(run.error));

    QCOMPARE(run.volume, 1.0f);
    auto amplitudes = toneAmplitudes(run.pcm, 440.0);
    trimTrailingSilence(amplitudes);
    const auto search = findPlateaus(amplitudes, {kToneAmplitude * 0.5});
    QVERIFY2(!search.error, qPrintable(search.error.value_or(QString())));
}

void TestSdlReplayGain::testClippingPreventionLiveToggle()
{
    const QString path = QDir::tempPath() + u"/dragon-replaygain-clipping.flac"_s;
    FixtureGuard guard{path};

    constexpr double kClippingSourceAmplitude = 0.5;
    constexpr double kClippingGain = 2.0;
    constexpr double kClippingPeak = 0.6;

    QVERIFY(writeTone(path, 440.0, kClippingSourceAmplitude, 66150));

    DragonSourceOptions options;
    options.setReplayGain(trackTags(dbForLinearGain(kClippingGain), kClippingPeak));

    const auto run = runWithLiveChanges(
        m_pcmCapturePath,
        path,
        options,
        [](DragonReplayGain *replayGain) {
            replayGain->setMode(DragonReplayGain::Mode::Track);
        },
        [](DragonReplayGain *replayGain) {
            QTest::qWait(300);
            replayGain->setPreventClipping(false);
            QTest::qWait(300);
            replayGain->setPreventClipping(true);
        },
        QByteArrayLiteral("1"),
        kSampleRate);
    QVERIFY2(run.error.isNull(), qPrintable(run.error));

    QCOMPARE(run.volume, 1.0f);
    const auto search = findPlateaus(toneAmplitudes(run.pcm, 440.0),
                                     {kClippingSourceAmplitude * peakCappedGain(kClippingGain, kClippingPeak),
                                      kClippingSourceAmplitude * kClippingGain,
                                      kClippingSourceAmplitude * peakCappedGain(kClippingGain, kClippingPeak)});
    QVERIFY2(!search.error, qPrintable(search.error.value_or(QString())));
}

void TestSdlReplayGain::testModeSwitchAndPreampTakeEffectLive()
{
    const QString path = QDir::tempPath() + u"/dragon-replaygain-modes.flac"_s;
    FixtureGuard guard{path};
    QVERIFY(writeTone(path, 440.0, kToneAmplitude, 66150));

    DragonReplayGainTags tags = trackTags(dbForLinearGain(0.5));
    tags.setAlbumGainDb(dbForLinearGain(0.25));
    DragonSourceOptions options;
    options.setReplayGain(tags);

    const auto run = runWithLiveChanges(
        m_pcmCapturePath,
        path,
        options,
        [](DragonReplayGain *replayGain) {
            replayGain->setMode(DragonReplayGain::Mode::Track);
        },
        [](DragonReplayGain *replayGain) {
            QTest::qWait(300);
            replayGain->setMode(DragonReplayGain::Mode::Album);
            QTest::qWait(300);
            replayGain->setPreampDb(dbForLinearGain(2.0));
            QTest::qWait(300);
            replayGain->setMode(DragonReplayGain::Mode::Off);
        },
        QByteArrayLiteral("1"),
        kSampleRate);
    QVERIFY2(run.error.isNull(), qPrintable(run.error));

    const auto search = findPlateaus(toneAmplitudes(run.pcm, 440.0), {kToneAmplitude * 0.5, kToneAmplitude * 0.25, kToneAmplitude * 0.5, kToneAmplitude});
    QVERIFY2(!search.error, qPrintable(search.error.value_or(QString())));
}

void TestSdlReplayGain::testUntaggedTrackUsesFallbackGain()
{
    const QString path = QDir::tempPath() + u"/dragon-replaygain-fallback.flac"_s;
    FixtureGuard guard{path};
    QVERIFY(writeTone(path, 440.0, kToneAmplitude, kSampleRate));

    const auto run = runWithLiveChanges(
        m_pcmCapturePath,
        path,
        DragonSourceOptions{},
        [](DragonReplayGain *replayGain) {
            replayGain->setMode(DragonReplayGain::Mode::Track);
            replayGain->setPreampDb(dbForLinearGain(2.0));
            replayGain->setFallbackGainDb(dbForLinearGain(0.25));
        },
        [](DragonReplayGain *replayGain) {
            QTest::qWait(300);
            replayGain->setFallbackGainDb(dbForLinearGain(0.5));
        },
        QByteArrayLiteral("1"),
        kSampleRate / 2);
    QVERIFY2(run.error.isNull(), qPrintable(run.error));

    const auto search = findPlateaus(toneAmplitudes(run.pcm, 440.0), {kToneAmplitude * 0.25, kToneAmplitude * 0.5});
    QVERIFY2(!search.error, qPrintable(search.error.value_or(QString())));
}

void TestSdlReplayGain::testGaplessTrackChangeAppliesNextTrackGain()
{
    const QString pathA = QDir::tempPath() + u"/dragon-replaygain-gapless-a.flac"_s;
    const QString pathB = QDir::tempPath() + u"/dragon-replaygain-gapless-b.flac"_s;
    FixtureGuard guardA{pathA};
    FixtureGuard guardB{pathB};
    QVERIFY(writeTone(pathA, 440.0, kToneAmplitude));
    QVERIFY(writeTone(pathB, 880.0, kToneAmplitude));

    DiskCaptureEnv capture(m_pcmCapturePath, QByteArrayLiteral("0.25"));

    DragonPlayer player;
    Diagnostics diagnostics(&player);
    PlayerHelper helper(&player);
    auto stateSpy = SignalSpyHelper::stateSpy(&player);

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonSourceOptions optionsA;
    optionsA.setReplayGain(trackTags(dbForLinearGain(0.5)));
    DragonSourceOptions optionsB;
    optionsB.setReplayGain(trackTags(dbForLinearGain(0.25)));
    const QUrl urlB = QUrl::fromLocalFile(pathB);

    QVERIFY2(helper.setSourceAndWait(QUrl::fromLocalFile(pathA), optionsA), "Track A failed to load");
    player.setNextSource(urlB, optionsB);
    QCOMPARE(player.nextSource(), urlB);
    QCOMPARE(player.nextSourceOptions(), optionsB);

    QVERIFY2(helper.playAndWait(), "Track A failed to start playing");
    QVERIFY2(QTest::qWaitFor(
                 [&]() {
                     return diagnostics.audioSamplesRead() > 0;
                 },
                 5000),
             "Pipeline did not start delivering audio");
    const int underrunsBefore = diagnostics.audioUnderrunCount();

    QVERIFY2(helper.waitForTrackChange(30000), "Gapless track change did not occur within timeout");
    QCOMPARE(player.source(), urlB);
    QCOMPARE(player.sourceOptions(), optionsB);
    QCOMPARE(player.nextSourceOptions(), DragonSourceOptions{});
    QVERIFY2(helper.verifyNoStopState(stateSpy), "Playback state stopped during gapless transition");
    QCOMPARE(diagnostics.audioUnderrunCount(), underrunsBefore);

    QVERIFY2(helper.waitForEndOfMedia(30000), "Track B did not reach EndOfMedia");
    QVERIFY2(helper.waitForState(DragonPlayer::PlaybackState::StoppedState, 10000), "Player did not stop after track B finished");
    QCOMPARE(player.audioOutput()->volume(), 1.0f);

    player.stop();

    const auto pcm = readRawF32Le(m_pcmCapturePath);
    QVERIFY2(pcm.size() >= 2u * kDurationFrames * kChannels, "Capture too short for two tracks");
    const auto amplitudeA = toneAmplitudes(pcm, 440.0);
    auto amplitudeB = toneAmplitudes(pcm, 880.0);
    trimTrailingSilence(amplitudeB);

    const auto searchA = findPlateaus(amplitudeA, {kToneAmplitude * 0.5}, false);
    QVERIFY2(!searchA.error, qPrintable(searchA.error.value_or(QString())));
    const auto searchB = findPlateaus(amplitudeB, {kToneAmplitude * 0.25});
    QVERIFY2(!searchB.error, qPrintable(searchB.error.value_or(QString())));

    const int lastAudibleA = lastWindowAbove(amplitudeA, 0.2);
    const int firstAudibleB = firstWindowAbove(amplitudeB, 0.1);
    QVERIFY2(lastAudibleA >= 0 && firstAudibleB >= 0, "Both tones should be audible in the capture");
    QVERIFY2(firstAudibleB <= lastAudibleA + 1, qPrintable(u"Gap of %1 windows between track A and track B"_s.arg(firstAudibleB - lastAudibleA - 1)));

    QFile::remove(m_pcmCapturePath);
}

void TestSdlReplayGain::testCrossfadeBetweenDifferentGains()
{
    const QString pathA = QDir::tempPath() + u"/dragon-replaygain-crossfade-a.flac"_s;
    const QString pathB = QDir::tempPath() + u"/dragon-replaygain-crossfade-b.flac"_s;
    FixtureGuard guardA{pathA};
    FixtureGuard guardB{pathB};
    QVERIFY(writeTone(pathA, 440.0, kToneAmplitude, 88200));
    QVERIFY(writeTone(pathB, 880.0, kToneAmplitude, 88200));

    DiskCaptureEnv capture(m_pcmCapturePath);

    DragonPlayer player;
    Diagnostics diagnostics(&player);
    PlayerHelper helper(&player);

    player.replayGain()->setMode(DragonReplayGain::Mode::Track);

    DragonSourceOptions optionsA;
    optionsA.setReplayGain(trackTags(dbForLinearGain(0.25)));
    DragonSourceOptions optionsB;
    optionsB.setCrossfadeDuration(1000ms);
    optionsB.setReplayGain(trackTags(dbForLinearGain(0.5)));

    QVERIFY2(helper.setSourceAndWait(QUrl::fromLocalFile(pathA), optionsA), "Track A failed to load");
    QVERIFY2(helper.playAndWait(), "Track A failed to start playing");

    QTest::qWait(400);
    player.setSource(QUrl::fromLocalFile(pathB), optionsB);

    QVERIFY2(helper.waitForState(DragonPlayer::PlaybackState::PlayingState, 10000), "Player did not stay PlayingState during crossfade");
    QCOMPARE(player.sourceOptions(), optionsB);
    QVERIFY2(helper.waitForEndOfMedia(30000), "Track B did not reach EndOfMedia");
    QVERIFY2(helper.waitForState(DragonPlayer::PlaybackState::StoppedState, 10000), "Player did not stop after track B finished");
    QCOMPARE(player.audioOutput()->volume(), 1.0f);

    player.stop();

    const auto pcm = readRawF32Le(m_pcmCapturePath);
    QVERIFY2(pcm.size() > 2u * kSampleRate * kChannels, "Capture too short");
    const auto amplitudeA = toneAmplitudes(pcm, 440.0);
    const auto amplitudeB = toneAmplitudes(pcm, 880.0);
    QVERIFY2(amplitudeA.size() > 30, "Capture too short for window analysis");

    const auto searchA = findPlateaus(amplitudeA, {kToneAmplitude * 0.25}, false);
    QVERIFY2(!searchA.error, qPrintable(searchA.error.value_or(QString())));
    QVERIFY2(searchA.firstRunStart <= 5, qPrintable(u"Track A did not reach its plateau early (window %1)"_s.arg(searchA.firstRunStart)));
    const auto searchB = findPlateaus(amplitudeB, {kToneAmplitude * 0.5});
    QVERIFY2(!searchB.error, qPrintable(searchB.error.value_or(QString())));

    const int fadeStart = firstWindowAbove(amplitudeB, 0.1);
    const int fadeEnd = lastWindowAbove(amplitudeA, 0.1);
    QVERIFY2(fadeStart > 3, "Track B audible before the crossfade");
    QVERIFY2(fadeEnd > fadeStart, "No overlapped crossfade window: track B started after track A ended");

    for (int w = fadeStart + 1; w <= fadeEnd; ++w) {
        QVERIFY2(amplitudeA[w] <= amplitudeA[w - 1] + 0.03,
                 qPrintable(u"440 Hz envelope not declining at window %1: %2 -> %3"_s.arg(w).arg(amplitudeA[w - 1], 0, 'f', 4).arg(amplitudeA[w], 0, 'f', 4)));
        QVERIFY2(amplitudeB[w] >= amplitudeB[w - 1] - 0.06,
                 qPrintable(u"880 Hz envelope not rising at window %1: %2 -> %3"_s.arg(w).arg(amplitudeB[w - 1], 0, 'f', 4).arg(amplitudeB[w], 0, 'f', 4)));
    }

    QFile::remove(m_pcmCapturePath);
}

QTEST_MAIN(TestSdlReplayGain)
#include "test_e2e_sdl_replaygain.moc"
