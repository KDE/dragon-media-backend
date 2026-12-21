/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include <QtTest>

#include "player/pipe.h"
#include "voice/voice.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

using namespace std::chrono_literals;

namespace
{

// Flat audio makes the gain math directly observable in the captured output.
std::vector<float> makeConstant(float amplitude, int frames, int channels)
{
    std::vector<float> samples;
    samples.reserve(static_cast<size_t>(frames * channels));
    for (int f = 0; f < frames; ++f) {
        for (int c = 0; c < channels; ++c) {
            samples.push_back(amplitude);
        }
    }
    return samples;
}

// One pipe's worth of flat audio: under the 65536-sample pipe capacity so
// test producers never block on a full ring buffer.
constexpr int kTestFrames = 32000;
constexpr int kTestChannels = 2;

void writeAll(Pipe<float> &pipe, const std::vector<float> &samples)
{
    std::stop_source source;
    const size_t written = pipe.producer().write(samples, source.get_token());
    QCOMPARE(written, samples.size());
}

std::vector<float> drainSpan(std::span<const float> span)
{
    return {span.begin(), span.end()};
}

std::unique_ptr<Voice> makeVoice(Pipe<float> *pipe, std::uint64_t generation, Voice::Notifiers notifiers = {})
{
    return std::make_unique<Voice>(pipe, generation, std::move(notifiers));
}

Voice::Notifiers fadingFinishedNotifiers(std::atomic<bool> &flag)
{
    Voice::Notifiers notifiers;
    notifiers.fadingFinished = [&flag](std::uint64_t) {
        flag.store(true, std::memory_order_release);
    };
    return notifiers;
}

}

// The voice render model can be driven deterministically on the test thread:
// Voice implements the AudioSinkStreamRenderer interface a backend stream
// pulls, so the crossfade/fade-in/seek logic is observable without any
// audio backend. There is no mixer: a crossfade here is two voices, the
// outgoing one demoted with a fade-out request, the incoming one owning the
// CrossfadeLink.
class TestVoice : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void testLatchHasZeroSwapWindowDropout();
    void testFadeInOnly();
    void testTransientStarvationVsRetirement();
    void testProducerDoneRetiresOnEmpty();
    void testSlowLoadEnvelopeHold();
    void testProcessFlushResetsFade();
    void testSeekGatingNearEos();
    void testCrossfadeMidPrimaryFadeInPreservesOutgoingGain();
    void testFadeCompletionReleasesUnderrunSuppression();
    void testFadingVoiceFormatStallTerminatesCleanly();
    void testDemotedVoiceDrainsStagedFlushBeforeFadeOut();
    void testPackedFlushStagingAndOverwrite();
    void testReplayGainPrimaryAndFadeIn();
    void testReplayGainPreservedOnDemoteToFading();
    void testReplayGainGaplessSameFormatMidQuantum();
    void testReplayGainGaplessFormatChangeBoundary();
    void testStagedFlushReplayGainPackingAndPreservation();
    void testResetForTeardownResetsReplayGain();
    void testLiveReplayGainUpdateAndPendingFlush();
    void testStagedFadeOutPackUnpackAndCas();
    void testVoicePauseFadeLifecycle();
};

void TestVoice::testLatchHasZeroSwapWindowDropout()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(0.5f, kTestFrames, kTestChannels));

    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(0ms);

    auto outgoing = makeVoice(&pipeA, 1);
    outgoing->setFormat(44100, kTestChannels);
    std::ignore = outgoing->publishInitialStream(0ms);
    QVERIFY(!outgoing->render(2048).empty());

    // Fade-out only (no fade-in, no slow-load hold): the very first render
    // after demotion must already produce the outgoing voice's fade-out
    // samples (no one-quantum dropout, no false underrun on the incoming
    // voice) even though the incoming pipe is still empty.
    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);

    const auto out = drainSpan(outgoing->render(2048));
    QVERIFY(!out.empty());
    QVERIFY(qAbs(out[0] - 0.5f) < 1e-6f);
    QVERIFY(out[out.size() - 2] < out[0]);

    // The incoming voice renders silence without counting an underrun while
    // the outgoing voice is still fading (outgoingActive suppresses it).
    QVERIFY(incoming->render(2048).empty());
    QCOMPARE(incoming->clock().underrunCount(), 0);
}

void TestVoice::testFadeInOnly()
{
    Pipe<float> pipeB;
    writeAll(pipeB, makeConstant(0.5f, kTestFrames, kTestChannels));

    auto incoming = makeVoice(&pipeB, 1);
    incoming->setFormat(44100, kTestChannels);
    std::ignore = incoming->publishInitialStream(0ms);
    // The pending fade-in applies once the native sample rate is known (the
    // pipeline does this at open()/installStream time).
    incoming->installStream(nullptr, 1000ms);

    const auto out = drainSpan(incoming->render(2048));
    QCOMPARE(out.size(), size_t{2048});
    // First frame of the fade-in starts at silence (sin(0) = 0).
    QVERIFY(qAbs(out[0]) < 1e-6f);
    QVERIFY(qAbs(out[out.size() - 1]) > 1e-3f);
    QCOMPARE(incoming->clock().underrunCount(), 0);
}

void TestVoice::testTransientStarvationVsRetirement()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    // The retiring pipe holds only a short tail so it drains mid-fade.
    writeAll(pipeA, makeConstant(0.5f, 2048, kTestChannels));

    std::atomic<bool> finished{false};
    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    auto outgoing = makeVoice(&pipeA, 1, fadingFinishedNotifiers(finished));
    outgoing->setFormat(44100, kTestChannels);
    std::ignore = outgoing->publishInitialStream(0ms);

    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, true);
    QVERIFY(!outgoing->render(2048).empty());

    // The retiring producer has NOT finished: even once its pipe runs dry the
    // fade-out advances over real callback quanta (the hold cannot deadlock
    // behind a stalled producer) and the voice stays unfinished.
    while (pipeA.consumer().ready() > 0) {
        std::ignore = outgoing->render(2048);
    }
    for (int i = 0; i < 3; ++i) {
        std::ignore = outgoing->render(2048);
    }
    QVERIFY(!finished.load(std::memory_order_acquire));

    // Once the producer feeds the pipe again the fade-out resumes.
    writeAll(pipeA, makeConstant(0.5f, kTestFrames, kTestChannels));
    QVERIFY(!outgoing->render(2048).empty());
    QVERIFY(!finished.load(std::memory_order_acquire));
}

void TestVoice::testProducerDoneRetiresOnEmpty()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(0.5f, 2048, kTestChannels));
    writeAll(pipeB, makeConstant(0.5f, kTestFrames, kTestChannels));

    std::atomic<bool> finished{false};
    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    auto outgoing = makeVoice(&pipeA, 1, fadingFinishedNotifiers(finished));
    outgoing->setFormat(44100, kTestChannels);
    std::ignore = outgoing->publishInitialStream(0ms);

    // The fade-out lasts 1000 ms but pipeA only holds ~23 ms: once it drains
    // and the producer is done, the voice must finish without waiting for
    // the full fade window.
    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);
    pipeA.setProducerDone(true);

    for (int i = 0; i < 600 && !finished.load(std::memory_order_acquire); ++i) {
        std::ignore = outgoing->render(2048);
    }
    QVERIFY(finished.load(std::memory_order_acquire));
}

void TestVoice::testSlowLoadEnvelopeHold()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(0.5f, kTestFrames, kTestChannels));

    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(1000ms);
    auto outgoing = makeVoice(&pipeA, 1);
    outgoing->setFormat(44100, kTestChannels);
    std::ignore = outgoing->publishInitialStream(0ms);

    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, true);

    // While the incoming track has not produced a sample the outgoing gain
    // must hold instead of ramping to silence before it ever starts.
    const auto held = drainSpan(outgoing->render(2048));
    QVERIFY(!held.empty());
    QVERIFY(qAbs(held[0] - 0.5f) < 1e-6f);

    // Feed the incoming track: its first non-empty render releases the hold.
    writeAll(pipeB, makeConstant(0.5f, kTestFrames, kTestChannels));
    incoming->setFormat(44100, kTestChannels);
    incoming->installStream(nullptr, 1000ms);
    QVERIFY(!incoming->render(2048).empty());

    const auto out = drainSpan(outgoing->render(2048));
    QVERIFY(!out.empty());
    // The fade-out resumes from the held gain (not collapsed by the stall)
    // and is falling again.
    QVERIFY(qAbs(out[0] - 0.5f) < 1e-4f);
    QVERIFY(out[out.size() - 2] < out[0]);
}

void TestVoice::testProcessFlushResetsFade()
{
    Pipe<float> pipe;
    writeAll(pipe, makeConstant(0.5f, kTestFrames, kTestChannels));

    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    std::ignore = primary->publishInitialStream(0ms);
    primary->installStream(nullptr, 1000ms);
    QVERIFY(!primary->render(2048).empty());
    QVERIFY(primary->clock().trackSamplesRendered() > 0);

    // A seek-style flush (staged offset + deferred flags) must drain the
    // pipe, clear the fade-in on the audio thread, and publish the new
    // stream; fresh samples then play at unity gain.
    primary->clock().setPositionOffset(0ms);
    std::ignore = primary->stageFlush(0ms);
    std::ignore = primary->render(2048);
    QCOMPARE(pipe.consumer().ready(), size_t{0});

    writeAll(pipe, makeConstant(0.5f, kTestFrames, kTestChannels));
    const auto out = drainSpan(primary->render(2048));
    QVERIFY(!out.empty());
    QVERIFY(qAbs(out[0] - 0.5f) < 1e-6f);
}

void TestVoice::testSeekGatingNearEos()
{
    Pipe<float> pipe;
    writeAll(pipe, makeConstant(0.5f, 1024, 2));

    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, 2);
    std::ignore = primary->publishInitialStream(0ms);

    const auto out1 = drainSpan(primary->render(2048));
    QCOMPARE(out1.size(), size_t{2048});

    // Now seek near EOF: stage a flush (gates the producer, mints the epoch).
    primary->clock().setPositionOffset(5000ms);
    const auto seekEpoch = primary->stageFlush(0ms);
    QVERIFY(!primary->clock().isQueueReady());

    // The render callback consumes the flush and calls beginStream(): the
    // producer gate reopens.
    std::ignore = primary->render(2048);
    QVERIFY(primary->clock().isQueueReady());

    const auto postSeekEpoch = primary->clock().streamEpoch();
    QCOMPARE(postSeekEpoch, seekEpoch);
    writeAll(pipe, makeConstant(0.5f, 512, 2));
    primary->clock().samplesProduced(postSeekEpoch, 1024);
    primary->clock().boundaryEndOfStream(postSeekEpoch);

    const auto out2 = drainSpan(primary->render(2048));
    QCOMPARE(out2.size(), size_t{1024});

    // All post-seek samples consumed, EOS must be pending and claimable.
    QVERIFY(primary->endOfStreamPending());
    QVERIFY(primary->tryClaimDrained());
}

void TestVoice::testCrossfadeMidPrimaryFadeInPreservesOutgoingGain()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(1.0f, 1000, 2));

    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(0ms);

    auto outgoing = makeVoice(&pipeA, 1);
    outgoing->setFormat(1000, 2); // 1 frame per ms -> exact gain math
    std::ignore = outgoing->publishInitialStream(0ms);
    outgoing->installStream(nullptr, 1000ms);

    // Advance the fade-in 200 frames -> gain reaches sin(0.2 * pi/2) ~= 0.309.
    QCOMPARE(drainSpan(outgoing->render(400)).size(), size_t{400});
    const float expectedGainAt200 = std::sin(0.2f * (std::numbers::pi_v<float> * 0.5f));

    // Crossfade to pipeB (still loading/empty, fadeIn 0 so no slow-load
    // hold): pipeA's fade-out must start at ~0.309 rather than jumping up
    // to 1.0 (a partially complete fade-in is preserved through its
    // mirrored current gain).
    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);

    const auto out = drainSpan(outgoing->render(200));
    QCOMPARE(out.size(), size_t{200});
    QVERIFY(qAbs(out[0] - expectedGainAt200) < 1e-4f);
    QVERIFY(out[out.size() - 2] < out[0]);
}

void TestVoice::testFadeCompletionReleasesUnderrunSuppression()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(0.5f, kTestFrames, kTestChannels));

    std::atomic<bool> finished{false};
    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(0ms);
    auto outgoing = makeVoice(&pipeA, 1, fadingFinishedNotifiers(finished));
    outgoing->setFormat(44100, kTestChannels);
    std::ignore = outgoing->publishInitialStream(0ms);

    outgoing->demoteToFading(incoming->crossfadeLink(), 500ms, false);

    // Drain the whole fade-out (500 ms = 22050 frames = 44100 samples; each
    // render consumes up to 2048 samples and the starvation path advances
    // the envelope on real quanta once the pipe is dry).
    for (int i = 0; i < 50 && !finished.load(std::memory_order_acquire); ++i) {
        std::ignore = outgoing->render(2048);
    }
    QVERIFY(finished.load(std::memory_order_acquire));

    // The link's outgoing voice is done: the starving incoming primary's
    // underruns count again (outgoingActive suppression released).
    QVERIFY(incoming->render(2048).empty());
    QCOMPARE(incoming->clock().underrunCount(), 1);
}

void TestVoice::testFadingVoiceFormatStallTerminatesCleanly()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;

    std::atomic<bool> finished{false};
    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(0ms);

    auto outgoing = makeVoice(&pipeA, 1, fadingFinishedNotifiers(finished));
    outgoing->setFormat(44100, kTestChannels);
    const auto epoch = outgoing->publishInitialStream(0ms);

    // 1024 stereo frames = 2048 samples at 44100 Hz followed by a 48000 Hz boundary
    // and buffered samples of the next track so the pipe is non-empty at the boundary.
    writeAll(pipeA, makeConstant(0.5f, 1024, kTestChannels));
    outgoing->clock().samplesProduced(epoch, 2048);
    QVERIFY(outgoing->clock().boundaryTrackStart(2, 48000, kTestChannels, 1000ms, epoch));
    writeAll(pipeA, makeConstant(0.25f, 1024, kTestChannels));
    outgoing->clock().samplesProduced(epoch, 2048);

    QCOMPARE(drainSpan(outgoing->render(1024)).size(), size_t{1024});

    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);
    QVERIFY(incoming->crossfadeLink()->outgoingActive.load(std::memory_order_acquire));

    QCOMPARE(drainSpan(outgoing->render(2048)).size(), size_t{1024});
    QVERIFY(!finished.load(std::memory_order_acquire));

    // Next pull hits a format stall in prepareReadBudget() on Role::Fading: must finish
    // cleanly, emit fadingFinished, and release outgoingActive on the link.
    QVERIFY(outgoing->render(2048).empty());
    QVERIFY(finished.load(std::memory_order_acquire));
    QVERIFY(!incoming->crossfadeLink()->outgoingActive.load(std::memory_order_acquire));
    QVERIFY(incoming->render(2048).empty());
    QCOMPARE(incoming->clock().underrunCount(), 1);
}

void TestVoice::testDemotedVoiceDrainsStagedFlushBeforeFadeOut()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;

    auto incoming = makeVoice(&pipeB, 2);
    std::ignore = incoming->publishInitialStream(0ms);
    incoming->setPendingFadeIn(0ms);

    auto outgoing = makeVoice(&pipeA, 1);
    outgoing->setFormat(44100, kTestChannels);
    const auto epoch1 = outgoing->publishInitialStream(0ms);

    // Stale pre-seek audio (0.25f) sitting in the outgoing pipe when a seek
    // flush is staged immediately before demotion to Role::Fading.
    writeAll(pipeA, makeConstant(0.25f, 1024, kTestChannels));
    outgoing->clock().samplesProduced(epoch1, 2048);
    const auto epoch2 = outgoing->stageFlush(0ms);
    QVERIFY(outgoing->isFlushPending());
    QVERIFY(!outgoing->clock().isQueueReady());

    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);

    // First render on the fading voice must consume the pending flush, drain all
    // stale pre-seek samples, publish epoch2, and open the producer gate.
    QVERIFY(outgoing->render(2048).empty());
    QVERIFY(!outgoing->isFlushPending());
    QCOMPARE(pipeA.consumer().ready(), size_t{0});
    QCOMPARE(outgoing->clock().streamEpoch(), epoch2);
    QVERIFY(outgoing->clock().isQueueReady());

    // Post-seek samples (0.8f) arrive and fade out cleanly without any 0.25f splice.
    // The prior dry-pipe starvation quantum advanced the 1000ms fade-out by 1024 frames.
    writeAll(pipeA, makeConstant(0.8f, 1024, kTestChannels));
    outgoing->clock().samplesProduced(epoch2, 2048);
    const auto out = drainSpan(outgoing->render(2048));
    QCOMPARE(out.size(), size_t{2048});
    const float expectedFirstSample = 0.8f * std::cos((1024.0f / 44100.0f) * (std::numbers::pi_v<float> * 0.5f));
    const float noAdvanceSample = 0.8f;
    QVERIFY2(qAbs(out[0] - expectedFirstSample) < qAbs(out[0] - noAdvanceSample), "fade-out did not advance over the dry-pipe starvation quantum");
    QVERIFY(qAbs(out[0] - expectedFirstSample) < 2e-4f);
    QVERIFY(out[out.size() - 2] < out[0]);
}

void TestVoice::testPackedFlushStagingAndOverwrite()
{
    Pipe<float> pipe;
    writeAll(pipe, makeConstant(0.5f, kTestFrames, kTestChannels));

    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    std::ignore = primary->publishInitialStream(0ms);

    // Stage a slow 1500ms flush, then overwrite with a 500ms flush before render()
    // consumes it; only the newer epoch and fade-in duration should apply.
    const auto ep1 = primary->stageFlush(1500ms);
    QVERIFY(primary->isFlushPending());
    const auto ep2 = primary->stageFlush(500ms);
    QVERIFY(ep2 > ep1);
    QVERIFY(primary->isFlushPending());

    QVERIFY(primary->render(2048).empty());
    QVERIFY(!primary->isFlushPending());
    QCOMPARE(primary->clock().streamEpoch(), ep2);

    // At 500ms @ 44100 Hz (= 22050 frames), 1024 stereo frames advances to
    // t = 1024 / 22050; equal-power fade-in reaches sin(t * pi / 2) (~0.0729).
    writeAll(pipe, makeConstant(0.5f, kTestFrames, kTestChannels));
    primary->clock().samplesProduced(ep2, static_cast<std::size_t>(kTestFrames) * kTestChannels);
    const auto out = drainSpan(primary->render(2048));
    QCOMPARE(out.size(), size_t{2048});
    const float expectedFrameEndGain = std::sin((1023.0f / 22050.0f) * (std::numbers::pi_v<float> * 0.5f));
    const float expectedLastSample = 0.5f * expectedFrameEndGain;
    QVERIFY2(qAbs(out.back() - expectedLastSample) < 1e-3f, "Overwritten fade-in duration must match 500ms, not 1500ms");
}

void TestVoice::testReplayGainPrimaryAndFadeIn()
{
    Pipe<float> pipe;
    writeAll(pipe, makeConstant(0.8f, kTestFrames, kTestChannels));

    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    primary->setInitialReplayGain(0.5f);
    std::ignore = primary->publishInitialStream(0ms);

    const auto out = drainSpan(primary->render(1024));
    QCOMPARE(out.size(), size_t{1024});
    for (float s : out) {
        QVERIFY(std::abs(s - 0.4f) < 1e-6f);
    }

    // Now test ReplayGain + fade-in: sample * replayGain * fadeInGain
    Pipe<float> pipe2;
    writeAll(pipe2, makeConstant(0.8f, kTestFrames, kTestChannels));

    auto primary2 = makeVoice(&pipe2, 2);
    primary2->setFormat(44100, kTestChannels);
    primary2->setInitialReplayGain(0.5f);
    std::ignore = primary2->publishInitialStream(0ms);
    primary2->installStream(nullptr, 1000ms);

    const auto out2 = drainSpan(primary2->render(2048));
    QCOMPARE(out2.size(), size_t{2048});
    QVERIFY(std::abs(out2[0]) < 1e-6f);
    const float expectedEndFadeGain = std::sin((1023.0f / 44100.0f) * (std::numbers::pi_v<float> * 0.5f));
    const float expectedLast = 0.8f * 0.5f * expectedEndFadeGain;
    QVERIFY(std::abs(out2.back() - expectedLast) < 1e-4f);
}

void TestVoice::testReplayGainPreservedOnDemoteToFading()
{
    Pipe<float> pipeA;
    Pipe<float> pipeB;
    writeAll(pipeA, makeConstant(0.8f, kTestFrames, kTestChannels));

    auto incoming = makeVoice(&pipeB, 2);
    incoming->setInitialReplayGain(1.25f);
    std::ignore = incoming->publishInitialStream(0ms);

    auto outgoing = makeVoice(&pipeA, 1);
    outgoing->setFormat(44100, kTestChannels);
    outgoing->setInitialReplayGain(0.5f);
    std::ignore = outgoing->publishInitialStream(0ms);
    outgoing->installStream(nullptr, 1000ms);

    // Advance fade-in partially (1024 frames)
    const auto midFadeIn = drainSpan(outgoing->render(2048));
    QCOMPARE(midFadeIn.size(), size_t{2048});
    const float endOfFadeInSample = midFadeIn.back();

    // Demote to fading: must preserve Track A's 0.5f ReplayGain and fade out
    // from currentGainForCrossfade() (pure fade gain) without a jump.
    outgoing->demoteToFading(incoming->crossfadeLink(), 1000ms, false);
    const auto fadingOut = drainSpan(outgoing->render(2048));
    QCOMPARE(fadingOut.size(), size_t{2048});
    QCOMPARE(outgoing->replayGain(), 0.5f);
    QVERIFY(std::abs(fadingOut[0] - endOfFadeInSample) < 1e-3f);
    QVERIFY(fadingOut.back() < fadingOut[0]);
}

void TestVoice::testReplayGainGaplessSameFormatMidQuantum()
{
    Pipe<float> pipe;
    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    primary->setInitialReplayGain(0.5f);
    const auto epoch = primary->publishInitialStream(0ms);

    // Track A: 300 stereo frames = 600 samples at amplitude 1.0, ReplayGain 0.5f -> 0.5f
    writeAll(pipe, makeConstant(1.0f, 300, kTestChannels));
    primary->clock().samplesProduced(epoch, 600);

    // Same-format boundary at sample 600: Track B has ReplayGain 0.25f
    QVERIFY(primary->clock().boundaryTrackStart(2, 44100, kTestChannels, 5000ms, epoch, 0.25f));

    // Track B: 724 stereo frames = 1448 samples at amplitude 1.0, ReplayGain 0.25f -> 0.25f
    writeAll(pipe, makeConstant(1.0f, 724, kTestChannels));
    primary->clock().samplesProduced(epoch, 1448);

    // Render a single 2048-sample quantum spanning the boundary at sample 600
    const auto out = drainSpan(primary->render(2048));
    QCOMPARE(out.size(), size_t{2048});
    for (std::size_t i = 0; i < 600; ++i) {
        QVERIFY2(std::abs(out[i] - 0.5f) < 1e-6f, qPrintable(QStringLiteral("sample %1 expected 0.5 got %2").arg(i).arg(out[i])));
    }
    for (std::size_t i = 600; i < 2048; ++i) {
        QVERIFY2(std::abs(out[i] - 0.25f) < 1e-6f, qPrintable(QStringLiteral("sample %1 expected 0.25 got %2").arg(i).arg(out[i])));
    }
    QCOMPARE(primary->replayGain(), 0.25f);
}

void TestVoice::testReplayGainGaplessFormatChangeBoundary()
{
    Pipe<float> pipe;
    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    primary->setInitialReplayGain(0.5f);
    const auto epoch = primary->publishInitialStream(0ms);

    // Track A: 200 frames = 400 samples at 44.1 kHz
    writeAll(pipe, makeConstant(1.0f, 200, kTestChannels));
    primary->clock().samplesProduced(epoch, 400);

    // Format-change boundary at sample 400: Track B is 48 kHz with ReplayGain 1.5f
    QVERIFY(primary->clock().boundaryTrackStart(2, 48000, kTestChannels, 5000ms, epoch, 1.5f));

    // Track B: 500 frames = 1000 samples at 48 kHz
    writeAll(pipe, makeConstant(1.0f, 500, kTestChannels));
    primary->clock().samplesProduced(epoch, 1000);

    // First render clamps to Track A's 400 samples
    const auto outA = drainSpan(primary->render(2048));
    QCOMPARE(outA.size(), size_t{400});
    for (float s : outA) {
        QVERIFY(std::abs(s - 0.5f) < 1e-6f);
    }

    // Next render stalls for format change
    QVERIFY(primary->render(2048).empty());

    // Main thread reopens at 48 kHz
    primary->setFormat(48000, kTestChannels);

    // First render of Track B pops the boundary in prepareReadBudget() and
    // applies Track B's 1.5f ReplayGain from its very first sample
    const auto outB = drainSpan(primary->render(1000));
    QCOMPARE(outB.size(), size_t{1000});
    for (float s : outB) {
        QVERIFY(std::abs(s - 1.5f) < 1e-6f);
    }
    QCOMPARE(primary->replayGain(), 1.5f);
}

void TestVoice::testStagedFlushReplayGainPackingAndPreservation()
{
    StagedFlush slot;

    // Bit-exact round-trip for powers of two and zero, plus max fade-in bound (65535 ms)
    for (const float exact : {0.0f, 0.5f, 1.0f, 2.0f}) {
        slot.store(42, DragonSourceOptions::MAX_CROSSFADE_DURATION, exact);
        const auto cmd = slot.take();
        QVERIFY(cmd.has_value());
        QCOMPARE(cmd->epoch, std::uint64_t{42});
        QCOMPARE(cmd->fadeIn, DragonSourceOptions::MAX_CROSSFADE_DURATION);
        QVERIFY(cmd->replayGain.has_value());
        QCOMPARE(*cmd->replayGain, exact);
    }

    // High-precision round-trip for arbitrary dB gains
    for (const double db : {-18.5, -7.42, -0.35, 3.14, 12.75}) {
        const float expected = static_cast<float>(std::pow(10.0, db / 20.0));
        slot.store(100, 1234ms, expected);
        const auto cmd = slot.take();
        QVERIFY(cmd.has_value());
        QCOMPARE(cmd->fadeIn, 1234ms);
        QVERIFY(cmd->replayGain.has_value());
        const double relErr = std::abs(*cmd->replayGain - expected) / expected;
        QVERIFY2(relErr < 1e-5, qPrintable(QStringLiteral("db=%1 relErr=%2").arg(db).arg(relErr)));
    }

    // Preservation of unconsumed ReplayGain across a subsequent std::nullopt overwrite
    slot.store(10, 500ms, 0.5f);
    slot.store(11, 250ms, std::nullopt);
    const auto preserved = slot.take();
    QVERIFY(preserved.has_value());
    QCOMPARE(preserved->epoch, std::uint64_t{11});
    QCOMPARE(preserved->fadeIn, 250ms);
    QVERIFY(preserved->replayGain.has_value());
    QCOMPARE(*preserved->replayGain, 0.5f);

    // Atomic gain switch at flush in Voice
    Pipe<float> pipe;
    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    primary->setInitialReplayGain(0.5f);
    std::ignore = primary->publishInitialStream(0ms);

    const auto ep = primary->stageFlush(0ms, 0.25f);
    // Subsequent same-track seek (std::nullopt) before audio callback consumes it
    const auto ep2 = primary->stageFlush(0ms, std::nullopt);
    QVERIFY(ep2 > ep);

    QVERIFY(primary->render(1024).empty());
    QCOMPARE(primary->clock().streamEpoch(), ep2);
    QCOMPARE(primary->replayGain(), 0.25f);

    writeAll(pipe, makeConstant(1.0f, 128, kTestChannels));
    primary->clock().samplesProduced(ep2, 256);
    const auto out = drainSpan(primary->render(256));
    QCOMPARE(out.size(), size_t{256});
    for (float s : out) {
        QVERIFY(std::abs(s - 0.25f) < 1e-6f);
    }
}

void TestVoice::testResetForTeardownResetsReplayGain()
{
    Pipe<float> pipe;
    auto primary = makeVoice(&pipe, 1);
    primary->setInitialReplayGain(0.35f);
    QCOMPARE(primary->replayGain(), 0.35f);

    primary->resetForTeardown();
    QCOMPARE(primary->replayGain(), 1.0f);
}

void TestVoice::testLiveReplayGainUpdateAndPendingFlush()
{
    Pipe<float> pipe;
    auto primary = makeVoice(&pipe, 1);
    primary->setFormat(44100, kTestChannels);
    primary->setInitialReplayGain(0.5f);
    std::ignore = primary->publishInitialStream(0ms);

    // Live update while rendering without flush
    writeAll(pipe, makeConstant(1.0f, 512, kTestChannels));
    const auto out1 = drainSpan(primary->render(256));
    QCOMPARE(out1.size(), size_t{256});
    for (float s : out1) {
        QVERIFY(std::abs(s - 0.5f) < 1e-6f);
    }

    primary->setReplayGain(0.25f);
    QCOMPARE(primary->replayGain(), 0.25f);
    const auto out2 = drainSpan(primary->render(256));
    QCOMPARE(out2.size(), size_t{256});
    for (float s : out2) {
        QVERIFY(std::abs(s - 0.25f) < 1e-6f);
    }

    // Live update while a staged flush is pending must update the staged flush too
    std::ignore = primary->stageFlush(0ms, 0.5f);
    primary->setReplayGain(0.75f);
    QCOMPARE(primary->replayGain(), 0.75f);
    // Consuming the staged flush must NOT revert the gain back to 0.5f
    std::ignore = primary->render(256);
    QVERIFY(std::abs(primary->replayGain() - 0.75f) < 1e-5f);
}

void TestVoice::testStagedFadeOutPackUnpackAndCas()
{
    StagedFadeOut staged;
    const auto initial = staged.load();
    QCOMPARE(initial.token, std::uint32_t{0});
    QCOMPARE(initial.action, StagedFadeOut::Action::None);
    QCOMPARE(initial.duration, 0ms);
    QVERIFY(!initial.incomingHasFadeIn);
    QVERIFY(!staged.isPauseFadePending());
    QVERIFY(!staged.tryFinishPauseFade(0));

    // Clamping and incomingHasFadeIn bit
    const auto t1 = staged.publishFadeOut(-50ms, true);
    QVERIFY(t1 > 0);
    QVERIFY(staged.isPauseFadePending());
    const auto cmd1 = staged.load();
    QCOMPARE(cmd1.token, t1);
    QCOMPARE(cmd1.action, StagedFadeOut::Action::FadeOut);
    QCOMPARE(cmd1.duration, 0ms);
    QVERIFY(cmd1.incomingHasFadeIn);

    const auto t2 = staged.publishFadeOut(DragonSourceOptions::MAX_CROSSFADE_DURATION + 5000ms, false);
    QVERIFY(t2 > t1);
    const auto cmd2 = staged.load();
    QCOMPARE(cmd2.token, t2);
    QCOMPARE(cmd2.action, StagedFadeOut::Action::FadeOut);
    QCOMPARE(cmd2.duration, DragonSourceOptions::MAX_CROSSFADE_DURATION);
    QVERIFY(!cmd2.incomingHasFadeIn);

    // CAS rejects stale token, accepts matching token once
    QVERIFY(!staged.tryFinishPauseFade(t1));
    QVERIFY(staged.isPauseFadePending());
    QVERIFY(staged.tryFinishPauseFade(t2));
    QVERIFY(!staged.isPauseFadePending());
    QCOMPARE(staged.load().action, StagedFadeOut::Action::None);
    QCOMPARE(staged.load().token, t2);
    QVERIFY(!staged.tryFinishPauseFade(t2));

    // publishCancel bumps token and invalidates pending pause fade
    const auto t3 = staged.publishFadeOut(250ms, false);
    QVERIFY(t3 > t2);
    QVERIFY(staged.isPauseFadePending());
    const auto t4 = staged.publishCancel();
    QVERIFY(t4 > t3);
    QVERIFY(!staged.isPauseFadePending());
    QCOMPARE(staged.load().action, StagedFadeOut::Action::Cancel);
    QVERIFY(!staged.tryFinishPauseFade(t3));
}

void TestVoice::testVoicePauseFadeLifecycle()
{
    Pipe<float> pipe;
    writeAll(pipe, makeConstant(1.0f, kTestFrames, kTestChannels));

    std::atomic<int> finishedCount{0};
    std::atomic<std::uint32_t> finishedToken{0};
    Voice::Notifiers notifiers;
    notifiers.pauseFadeFinished = [&](std::uint64_t, std::uint32_t token) {
        finishedToken.store(token, std::memory_order_release);
        finishedCount.fetch_add(1, std::memory_order_acq_rel);
    };

    auto primary = makeVoice(&pipe, 1, std::move(notifiers));
    primary->setFormat(1000, kTestChannels); // 1 frame per ms
    const auto epoch = primary->publishInitialStream(0ms);
    primary->clock().samplesProduced(epoch, static_cast<std::size_t>(kTestFrames) * kTestChannels);

    const auto token = primary->beginPauseFadeOut(100ms);
    QVERIFY(primary->isPauseFadePending());

    // First half (50 frames = 100 samples) decays smoothly
    const auto chunk1 = drainSpan(primary->render(100));
    QCOMPARE(chunk1.size(), size_t{100});
    QVERIFY(qAbs(chunk1.front() - 1.0f) < 1e-4f);
    QVERIFY(chunk1.back() < chunk1.front());
    QCOMPARE(finishedCount.load(std::memory_order_acquire), 0);

    // Second half completes the fade (requesting more than remaining 50 frames clamps budget)
    const auto chunk2 = drainSpan(primary->render(400));
    QCOMPARE(chunk2.size(), size_t{100});
    QVERIFY(chunk2.back() < 0.05f);
    QCOMPARE(finishedCount.load(std::memory_order_acquire), 1);
    QCOMPARE(finishedToken.load(std::memory_order_acquire), token);

    // HoldingSilence: does not pull from pipe, does not count underruns, does not re-fire notifier
    const std::size_t readyBeforeHold = pipe.consumer().ready();
    QVERIFY(primary->render(200).empty());
    QCOMPARE(pipe.consumer().ready(), readyBeforeHold);
    QCOMPARE(primary->clock().underrunCount(), 0);
    QCOMPARE(finishedCount.load(std::memory_order_acquire), 1);

    // Cancel resumes normal full-gain rendering
    primary->cancelPauseFade();
    QVERIFY(!primary->isPauseFadePending());
    const auto resumed = drainSpan(primary->render(100));
    QCOMPARE(resumed.size(), size_t{100});
    QVERIFY(qAbs(resumed.front() - 1.0f) < 1e-5f);

    // Early EOF during pause fade fires pauseFadeFinished and suppresses endOfStreamPending()
    Pipe<float> shortPipe;
    writeAll(shortPipe, makeConstant(1.0f, 30, kTestChannels));
    shortPipe.setProducerDone(true);

    finishedCount.store(0, std::memory_order_release);
    Voice::Notifiers eosNotifiers;
    eosNotifiers.pauseFadeFinished = [&](std::uint64_t, std::uint32_t) {
        finishedCount.fetch_add(1, std::memory_order_acq_rel);
    };
    auto shortVoice = makeVoice(&shortPipe, 2, std::move(eosNotifiers));
    shortVoice->setFormat(1000, kTestChannels);
    const auto shortEpoch = shortVoice->publishInitialStream(0ms);
    shortVoice->clock().samplesProduced(shortEpoch, 60);
    QVERIFY(shortVoice->clock().boundaryEndOfStream(shortEpoch));

    shortVoice->beginPauseFadeOut(200ms);
    const auto tail = drainSpan(shortVoice->render(200));
    QCOMPARE(tail.size(), size_t{60});
    QCOMPARE(finishedCount.load(std::memory_order_acquire), 1);
    QVERIFY(!shortVoice->endOfStreamPending());

    // After cancelling pause fade, EOS becomes visible again
    shortVoice->cancelPauseFade();
    QVERIFY(shortVoice->render(200).empty());
    QVERIFY(shortVoice->endOfStreamPending());
}

QTEST_GUILESS_MAIN(TestVoice)
#include "test_voice.moc"
