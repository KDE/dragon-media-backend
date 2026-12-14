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
    name: "DragonSpectrumAnalyzerQml"

    DragonPlayer {
        id: testPlayer
    }

    DragonSpectrumAnalyzer {
        id: analyzer
        player: testPlayer
    }

    readonly property int boundMode: analyzer.mode
    readonly property int boundFrameRate: analyzer.frameRate
    readonly property bool boundActive: analyzer.active
    property int frameCount: 0

    Connections {
        target: analyzer
        function onFrameReady() {
            root.frameCount += 1
        }
    }

    SignalSpy {
        id: frameRateSpy
        target: analyzer
        signalName: "frameRateChanged"
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        testPlayer.stop()
        testPlayer.source = ""
        analyzer.player = testPlayer
        analyzer.mode = DragonSpectrumAnalyzer.Off
        analyzer.frameRate = 60
        root.frameCount = 0
        frameRateSpy.clear()
    }

    function cleanup() {
        testPlayer.stop()
        testPlayer.source = ""
        analyzer.player = testPlayer
        analyzer.mode = DragonSpectrumAnalyzer.Off
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_requiredPlayerAndEnums() {
        let missingPlayerError = false
        try {
            Qt.createQmlObject(`
                import org.kde.dragonmediabackend
                DragonSpectrumAnalyzer { }
            `, root)
        } catch (e) {
            missingPlayerError = true
        }
        verify(missingPlayerError, "DragonSpectrumAnalyzer must require player at creation time")

        compare(DragonSpectrumAnalyzer.Off, 0)
        verify(DragonSpectrumAnalyzer.BarsOnly !== DragonSpectrumAnalyzer.DetailedOnly)
        verify(DragonSpectrumAnalyzer.DetailedOnly !== DragonSpectrumAnalyzer.Both)
        compare(DragonSpectrumAnalyzer.Mono, 0)
        verify(DragonSpectrumAnalyzer.Mono !== DragonSpectrumAnalyzer.Stereo)
    }

    function test_defaultsAndFrameRateClamping() {
        compare(analyzer.player, testPlayer)
        compare(root.boundMode, DragonSpectrumAnalyzer.Off)
        compare(analyzer.channelMode, DragonSpectrumAnalyzer.Mono)
        compare(root.boundFrameRate, 60)
        compare(root.boundActive, false)

        analyzer.channelMode = DragonSpectrumAnalyzer.Stereo
        compare(analyzer.channelMode, DragonSpectrumAnalyzer.Stereo)
        analyzer.channelMode = DragonSpectrumAnalyzer.Mono

        analyzer.frameRate = 0
        compare(root.boundFrameRate, 1)
        compare(frameRateSpy.count, 1)

        analyzer.frameRate = -30
        compare(root.boundFrameRate, 1)
        compare(frameRateSpy.count, 1)

        analyzer.frameRate = 30
        compare(root.boundFrameRate, 30)
        compare(frameRateSpy.count, 2)
    }

    function test_reactiveActiveAndFrameDelivery() {
        analyzer.mode = DragonSpectrumAnalyzer.BarsOnly
        compare(root.boundActive, false)

        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)

        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
        tryCompare(root, "boundActive", true)
        tryVerify(() => root.frameCount > 0, 5000)

        analyzer.mode = DragonSpectrumAnalyzer.Off
        tryCompare(root, "boundActive", false)
        wait(50)
        const countAfterOff = root.frameCount
        wait(100)
        compare(root.frameCount, countAfterOff)

        analyzer.mode = DragonSpectrumAnalyzer.Both
        tryCompare(root, "boundActive", true)

        testPlayer.stop()
        tryCompare(root, "boundActive", false)
    }

    function test_modeBeforePlayerInitOrder() {
        const dynamicAnalyzer = Qt.createQmlObject(`
            import org.kde.dragonmediabackend
            DragonSpectrumAnalyzer {
                mode: DragonSpectrumAnalyzer.DetailedOnly
                player: testPlayer
            }
        `, root)
        verify(dynamicAnalyzer !== null)
        compare(dynamicAnalyzer.mode, DragonSpectrumAnalyzer.DetailedOnly)
        compare(dynamicAnalyzer.active, false)

        let dynamicFrames = 0
        const onFrame = function() {
            dynamicFrames += 1
        }
        dynamicAnalyzer.frameReady.connect(onFrame)

        // Prevent duplicate-tap warning from the shared root analyzer.
        analyzer.player = null

        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)
        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
        tryCompare(dynamicAnalyzer, "active", true)
        tryVerify(() => dynamicFrames > 0, 5000)

        dynamicAnalyzer.frameReady.disconnect(onFrame)
        dynamicAnalyzer.destroy()
        wait(0)
    }

    function test_dynamicDetachAndReattach() {
        analyzer.mode = DragonSpectrumAnalyzer.BarsOnly
        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)
        testPlayer.play()
        tryCompare(root, "boundActive", true)
        tryVerify(() => root.frameCount > 0, 5000)

        analyzer.player = null
        compare(analyzer.player, null)
        tryCompare(root, "boundActive", false)
        wait(50)
        const countAfterDetach = root.frameCount
        wait(100)
        compare(root.frameCount, countAfterDetach)

        analyzer.player = testPlayer
        compare(analyzer.player, testPlayer)
        tryCompare(root, "boundActive", true)
        tryVerify(() => root.frameCount > countAfterDetach, 5000)
    }

    function test_playerDestroyedFirst() {
        const dynamicPlayer = Qt.createQmlObject(`
            import org.kde.dragonmediabackend
            DragonPlayer { }
        `, root)
        verify(dynamicPlayer !== null)

        const dynamicAnalyzer = Qt.createQmlObject(`
            import org.kde.dragonmediabackend
            DragonSpectrumAnalyzer {
                player: null
            }
        `, root)
        dynamicAnalyzer.player = dynamicPlayer
        dynamicAnalyzer.mode = DragonSpectrumAnalyzer.BarsOnly

        dynamicPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(dynamicPlayer, "status", DragonPlayer.LoadedMedia)
        dynamicPlayer.play()
        tryCompare(dynamicPlayer, "playbackState", DragonPlayer.PlayingState)
        tryCompare(dynamicAnalyzer, "active", true)

        dynamicPlayer.destroy()
        tryCompare(dynamicAnalyzer, "player", null)
        compare(dynamicAnalyzer.active, false)

        dynamicAnalyzer.destroy()
        wait(0)
    }

    function test_pausedStateActiveTransitions() {
        analyzer.mode = DragonSpectrumAnalyzer.BarsOnly
        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)

        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
        tryCompare(root, "boundActive", true)

        testPlayer.pause()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PausedState)
        compare(root.boundActive, false)

        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
        compare(root.boundActive, true)

        testPlayer.stop()
        tryCompare(testPlayer, "playbackState", DragonPlayer.StoppedState)
        compare(root.boundActive, false)
    }
}
