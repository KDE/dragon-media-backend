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

    TestAnalyzerHost {
        id: host
        player: testPlayer
    }

    property dragonFftFrame lastFrame
    property dragonFftFrame emptyFrame
    property dragonFftFrame copyA
    property dragonFftFrame copyB
    property int frameCount: 0

    readonly property int barCount: root.lastFrame.bars.length
    readonly property real firstBar: root.lastFrame.bars.length > 0 ? root.lastFrame.bars[0] : -1
    readonly property real barEnergy: root.sumAbsValues(root.lastFrame.bars)

    Connections {
        target: host.analyzer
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
        host.analyzer.mode = mode
        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)
        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        testPlayer.stop()
        testPlayer.source = ""
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        host.analyzer.frameRate = 60
        root.lastFrame = root.emptyFrame
        root.copyA = root.emptyFrame
        root.copyB = root.emptyFrame
        root.frameCount = 0
    }

    function cleanup() {
        testPlayer.stop()
        testPlayer.source = ""
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_defaultFrame() {
        compare(root.emptyFrame.bars.length, 24)
        compare(root.emptyFrame.frequencies.length, 512)
        verify(root.allZero(root.emptyFrame.bars))
        verify(root.allZero(root.emptyFrame.frequencies))
        compare(root.emptyFrame.timestamp.valid, true)
        compare(root.emptyFrame.timestamp.milliseconds, 0)
    }

    function test_livePayload() {
        root.startPlayback(DragonSpectrumAnalyzer.Both)

        tryVerify(() => root.frameCount > 0 && root.hasNonZero(root.lastFrame.bars), 5000)

        compare(root.barCount, 24)
        compare(root.lastFrame.frequencies.length, 512)
        verify(root.allFinite(root.lastFrame.bars))
        verify(root.allFinite(root.lastFrame.frequencies))
        verify(root.hasNonZero(root.lastFrame.bars))
        verify(root.hasNonZero(root.lastFrame.frequencies))
        compare(root.lastFrame.timestamp.valid, true)
    }

    function test_modeDependentContent() {
        root.startPlayback(DragonSpectrumAnalyzer.BarsOnly)

        tryVerify(() => root.frameCount > 0 && root.hasNonZero(root.lastFrame.bars), 5000)
        compare(root.lastFrame.bars.length, 24)
        compare(root.lastFrame.frequencies.length, 512)
        verify(root.allFinite(root.lastFrame.bars))
        verify(root.hasNonZero(root.lastFrame.bars))
        verify(root.allZero(root.lastFrame.frequencies))

        testPlayer.stop()
        testPlayer.source = ""
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        root.lastFrame = root.emptyFrame
        root.frameCount = 0

        root.startPlayback(DragonSpectrumAnalyzer.DetailedOnly)

        tryVerify(() => root.frameCount > 0 && root.hasNonZero(root.lastFrame.frequencies), 5000)
        compare(root.lastFrame.bars.length, 24)
        compare(root.lastFrame.frequencies.length, 512)
        verify(root.allZero(root.lastFrame.bars))
        verify(root.allFinite(root.lastFrame.frequencies))
        verify(root.hasNonZero(root.lastFrame.frequencies))
    }

    function test_reactivity() {
        compare(root.firstBar, 0)
        compare(root.barEnergy, 0)

        root.startPlayback(DragonSpectrumAnalyzer.BarsOnly)

        tryVerify(() => root.frameCount > 0 && root.barEnergy > 0, 5000)
        const firstCount = root.frameCount
        const firstEnergy = root.barEnergy
        compare(root.firstBar, root.lastFrame.bars[0])

        tryVerify(() => root.frameCount > firstCount && root.barEnergy !== firstEnergy, 5000)
        compare(root.firstBar, root.lastFrame.bars[0])
        compare(root.barEnergy, root.sumAbsValues(root.lastFrame.bars))
    }

    function test_copyIsolation() {
        root.startPlayback(DragonSpectrumAnalyzer.Both)

        tryVerify(() => root.frameCount > 0 && root.hasNonZero(root.lastFrame.bars), 5000)

        root.copyA = root.lastFrame
        root.copyB = root.lastFrame

        const snapshotBars = Array.from(root.copyA.bars)
        const snapshotTimestampMs = root.copyA.timestamp.milliseconds

        compare(root.copyB.bars.length, 24)
        compare(root.copyB.frequencies.length, 512)
        compare(root.copyB.timestamp.milliseconds, snapshotTimestampMs)
        for (let i = 0; i < snapshotBars.length; ++i) {
            compare(root.copyB.bars[i], snapshotBars[i])
        }

        // Stop and overwrite lastFrame; previously captured snapshots remain intact.
        testPlayer.stop()
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        root.lastFrame = root.emptyFrame

        compare(root.copyA.timestamp.milliseconds, snapshotTimestampMs)
        compare(root.copyB.timestamp.milliseconds, snapshotTimestampMs)
        for (let i = 0; i < snapshotBars.length; ++i) {
            compare(root.copyA.bars[i], snapshotBars[i])
            compare(root.copyB.bars[i], snapshotBars[i])
        }
    }
}
