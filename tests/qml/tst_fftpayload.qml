/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

pragma ComponentBehavior: Bound

import QtQml
import QtTest
import org.kde.dragonmediabackend
import org.kde.dragonmediabackend.test

TestCase {
    id: root
    name: "DragonFftFramePayloadQml"

    DragonPlayer {
        id: testPlayer
    }

    DragonSpectrumAnalyzer {
        id: analyzer
        player: testPlayer
    }

    property dragonFftFrame lastFrame
    property dragonFftFrame emptyFrame
    property dragonFftFrame copyA
    property dragonFftFrame copyB
    property int frameCount: 0

    readonly property int barCount: root.lastFrame.channels.length > 0 ? root.lastFrame.channels[0].bars.length : 0
    readonly property real firstBar: root.barCount > 0 ? root.lastFrame.channels[0].bars[0] : -1
    readonly property real barEnergy: root.lastFrame.channels.length > 0 ? root.sumAbsValues(root.lastFrame.channels[0].bars) : 0

    Connections {
        target: analyzer
        function onFrameReady(frame: dragonFftFrame) {
            root.lastFrame = frame
            root.frameCount += 1
        }
    }

    function sumAbsValues(values: var): real {
        let total = 0
        for (let i = 0; i < values.length; ++i) {
            total += Math.abs(values[i])
        }
        return total
    }

    function allZero(values: var): bool {
        for (let i = 0; i < values.length; ++i) {
            if (values[i] !== 0) {
                return false
            }
        }
        return true
    }

    function hasNonZero(values: var): bool {
        for (let i = 0; i < values.length; ++i) {
            if (values[i] !== 0) {
                return true
            }
        }
        return false
    }

    function allFinite(values: var): bool {
        for (let i = 0; i < values.length; ++i) {
            if (!Number.isFinite(values[i])) {
                return false
            }
        }
        return true
    }

    function startPlayback(mode: int) {
        analyzer.mode = mode
        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)
        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        testPlayer.stop()
        testPlayer.source = ""
        analyzer.mode = DragonSpectrumAnalyzer.Off
        analyzer.channelMode = DragonSpectrumAnalyzer.Mono
        analyzer.frameRate = 60
        root.lastFrame = root.emptyFrame
        root.copyA = root.emptyFrame
        root.copyB = root.emptyFrame
        root.frameCount = 0
    }

    function cleanup() {
        testPlayer.stop()
        testPlayer.source = ""
        analyzer.mode = DragonSpectrumAnalyzer.Off
        analyzer.channelMode = DragonSpectrumAnalyzer.Mono
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_defaultFrame() {
        compare(root.emptyFrame.channelMode, DragonSpectrumAnalyzer.Mono)
        compare(root.emptyFrame.channels.length, 0)
        compare(root.emptyFrame.timestamp.valid, true)
        compare(root.emptyFrame.timestamp.milliseconds, 0)
    }

    function test_livePayload() {
        root.startPlayback(DragonSpectrumAnalyzer.Both)

        tryVerify(() => root.frameCount > 0 && root.lastFrame.channels.length === 1 && root.hasNonZero(root.lastFrame.channels[0].bars), 5000)

        compare(root.lastFrame.channelMode, DragonSpectrumAnalyzer.Mono)
        compare(root.lastFrame.channels.length, 1)
        compare(root.lastFrame.channels[0].empty, false)
        compare(root.barCount, 24)
        compare(root.lastFrame.channels[0].frequencies.length, 512)
        verify(root.allFinite(root.lastFrame.channels[0].bars))
        verify(root.allFinite(root.lastFrame.channels[0].frequencies))
        verify(root.hasNonZero(root.lastFrame.channels[0].bars))
        verify(root.hasNonZero(root.lastFrame.channels[0].frequencies))
        compare(root.lastFrame.timestamp.valid, true)
    }

    function test_stereoPayload() {
        analyzer.channelMode = DragonSpectrumAnalyzer.Stereo
        root.startPlayback(DragonSpectrumAnalyzer.Both)

        tryVerify(() => root.frameCount > 0 && root.lastFrame.channels.length === 2 && !root.lastFrame.channels[0].empty, 5000)

        compare(root.lastFrame.channelMode, DragonSpectrumAnalyzer.Stereo)
        compare(root.lastFrame.channels.length, 2)
        compare(root.lastFrame.channels[0].empty, false)
        compare(root.lastFrame.channels[1].empty, false)
        compare(root.lastFrame.channels[0].bars.length, 24)
        compare(root.lastFrame.channels[1].bars.length, 24)
        compare(root.lastFrame.channels[0].frequencies.length, 512)
        compare(root.lastFrame.channels[1].frequencies.length, 512)
        verify(root.allFinite(root.lastFrame.channels[0].bars))
        verify(root.allFinite(root.lastFrame.channels[1].bars))
        verify(root.hasNonZero(root.lastFrame.channels[0].bars))
        verify(root.hasNonZero(root.lastFrame.channels[1].bars))
    }

    function test_modeDependentContent() {
        root.startPlayback(DragonSpectrumAnalyzer.BarsOnly)

        tryVerify(() => root.frameCount > 0 && root.lastFrame.channels.length === 1 && root.hasNonZero(root.lastFrame.channels[0].bars), 5000)
        compare(root.lastFrame.channels[0].bars.length, 24)
        compare(root.lastFrame.channels[0].frequencies.length, 512)
        verify(root.allFinite(root.lastFrame.channels[0].bars))
        verify(root.hasNonZero(root.lastFrame.channels[0].bars))
        verify(root.allZero(root.lastFrame.channels[0].frequencies))

        testPlayer.stop()
        testPlayer.source = ""
        analyzer.mode = DragonSpectrumAnalyzer.Off
        root.lastFrame = root.emptyFrame
        root.frameCount = 0

        root.startPlayback(DragonSpectrumAnalyzer.DetailedOnly)

        tryVerify(() => root.frameCount > 0 && root.lastFrame.channels.length === 1 && root.hasNonZero(root.lastFrame.channels[0].frequencies), 5000)
        compare(root.lastFrame.channels[0].bars.length, 24)
        compare(root.lastFrame.channels[0].frequencies.length, 512)
        verify(root.allZero(root.lastFrame.channels[0].bars))
        verify(root.allFinite(root.lastFrame.channels[0].frequencies))
        verify(root.hasNonZero(root.lastFrame.channels[0].frequencies))
    }

    function test_reactivity() {
        compare(root.firstBar, -1)
        compare(root.barEnergy, 0)

        root.startPlayback(DragonSpectrumAnalyzer.BarsOnly)

        tryVerify(() => root.frameCount > 0 && root.barEnergy > 0, 5000)
        const firstCount = root.frameCount
        const firstEnergy = root.barEnergy
        compare(root.firstBar, root.lastFrame.channels[0].bars[0])

        tryVerify(() => root.frameCount > firstCount && root.barEnergy !== firstEnergy, 5000)
        compare(root.firstBar, root.lastFrame.channels[0].bars[0])
        compare(root.barEnergy, root.sumAbsValues(root.lastFrame.channels[0].bars))
    }

    function test_copyIsolation() {
        root.startPlayback(DragonSpectrumAnalyzer.Both)

        tryVerify(() => root.frameCount > 0 && root.lastFrame.channels.length === 1 && root.hasNonZero(root.lastFrame.channels[0].bars), 5000)

        root.copyA = root.lastFrame
        root.copyB = root.lastFrame

        const snapshotBars = Array.from(root.copyA.channels[0].bars)
        const snapshotTimestampMs = root.copyA.timestamp.milliseconds

        compare(root.copyB.channels[0].bars.length, 24)
        compare(root.copyB.channels[0].frequencies.length, 512)
        compare(root.copyB.timestamp.milliseconds, snapshotTimestampMs)
        for (let i = 0; i < snapshotBars.length; ++i) {
            compare(root.copyB.channels[0].bars[i], snapshotBars[i])
        }

        // Stop and overwrite lastFrame; previously captured snapshots remain intact.
        testPlayer.stop()
        analyzer.mode = DragonSpectrumAnalyzer.Off
        root.lastFrame = root.emptyFrame

        compare(root.copyA.timestamp.milliseconds, snapshotTimestampMs)
        compare(root.copyB.timestamp.milliseconds, snapshotTimestampMs)
        for (let i = 0; i < snapshotBars.length; ++i) {
            compare(root.copyA.channels[0].bars[i], snapshotBars[i])
            compare(root.copyB.channels[0].bars[i], snapshotBars[i])
        }
    }
}
