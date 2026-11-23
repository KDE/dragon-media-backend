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

    TestAnalyzerHost {
        id: host
        player: testPlayer
    }

    readonly property int boundMode: host.analyzer.mode
    readonly property int boundFrameRate: host.analyzer.frameRate
    readonly property bool boundActive: host.analyzer.active
    property int frameCount: 0

    Connections {
        target: host.analyzer
        function onFrameReady() {
            root.frameCount += 1
        }
    }

    SignalSpy {
        id: frameRateSpy
        target: host.analyzer
        signalName: "frameRateChanged"
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        testPlayer.stop()
        testPlayer.source = ""
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        host.analyzer.frameRate = 60
        root.frameCount = 0
        frameRateSpy.clear()
    }

    function cleanup() {
        testPlayer.stop()
        testPlayer.source = ""
        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_uncreatableAndEnums() {
        let analyzerError = false
        try {
            Qt.createQmlObject(`
                import org.kde.dragonmediabackend
                DragonSpectrumAnalyzer { }
            `, root)
        } catch (e) {
            analyzerError = true
        }
        verify(analyzerError, "DragonSpectrumAnalyzer must not be directly creatable in QML")

        compare(DragonSpectrumAnalyzer.Off, 0)
        verify(DragonSpectrumAnalyzer.BarsOnly !== DragonSpectrumAnalyzer.DetailedOnly)
        verify(DragonSpectrumAnalyzer.DetailedOnly !== DragonSpectrumAnalyzer.Both)
    }

    function test_defaultsAndFrameRateClamping() {
        compare(root.boundMode, DragonSpectrumAnalyzer.Off)
        compare(root.boundFrameRate, 60)
        compare(root.boundActive, false)

        host.analyzer.frameRate = 0
        compare(root.boundFrameRate, 1)
        compare(frameRateSpy.count, 1)

        host.analyzer.frameRate = -30
        compare(root.boundFrameRate, 1)
        compare(frameRateSpy.count, 1)

        host.analyzer.frameRate = 30
        compare(root.boundFrameRate, 30)
        compare(frameRateSpy.count, 2)
    }

    function test_reactiveActiveAndFrameDelivery() {
        host.analyzer.mode = DragonSpectrumAnalyzer.BarsOnly
        compare(root.boundActive, false)

        testPlayer.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(testPlayer, "status", DragonPlayer.LoadedMedia)

        testPlayer.play()
        tryCompare(testPlayer, "playbackState", DragonPlayer.PlayingState)
        tryCompare(root, "boundActive", true)
        tryVerify(() => root.frameCount > 0, 5000)

        host.analyzer.mode = DragonSpectrumAnalyzer.Off
        tryCompare(root, "boundActive", false)
        wait(50)
        const countAfterOff = root.frameCount
        wait(100)
        compare(root.frameCount, countAfterOff)

        host.analyzer.mode = DragonSpectrumAnalyzer.Both
        tryCompare(root, "boundActive", true)

        testPlayer.stop()
        tryCompare(root, "boundActive", false)
    }
}
