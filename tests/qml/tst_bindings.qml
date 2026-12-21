/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtTest
import org.kde.dragonmediabackend
import org.kde.dragonmediabackend.test

TestCase {
    id: root
    name: "DragonBindingsQml"

    QtObject {
        id: host
        property string title: "Initial Title"
    }

    DragonPlayer {
        id: boundPlayer

        readonly property string timeLabel: position.formatted() + " / " + duration.formatted()
        readonly property real progress: duration.valid && duration.milliseconds > 0
            ? position.milliseconds / duration.milliseconds : 0.0
        readonly property bool seekSliderEnabled: seekable && duration.valid
        readonly property bool isPlaying: playbackState === DragonPlayer.PlayingState
        readonly property string soundState: audioOutput.muted || audioOutput.volume === 0.0
            ? "silent" : "audible"
    }

    Item {
        id: stateContainer
        state: ""

        states: [
            State {
                name: "ducked"
                PropertyChanges {
                    boundPlayer.audioOutput.volume: 0.2
                    boundPlayer.audioOutput.muted: false
                    boundPlayer.streamName: "Ducked"
                }
            }
        ]
    }

    QtObject {
        id: mockSlider
        property bool pressed: false
        property real value: 0
    }

    Binding {
        target: mockSlider
        property: "value"
        value: boundPlayer.position.milliseconds
        when: !mockSlider.pressed
        restoreMode: Binding.RestoreNone
    }

    QtObject {
        id: mockVolumeSlider
        property real value: 1.0
        onValueChanged: boundPlayer.audioOutput.volume = value
    }

    Binding {
        target: mockVolumeSlider
        property: "value"
        value: boundPlayer.audioOutput.volume
        restoreMode: Binding.RestoreNone
    }

    Component {
        id: groupedPlayerComponent
        DragonPlayer {
            property int targetMarkMs: 1750
            property int targetPauseFadeMs: 250
            property int targetStopFadeMs: 400
            property real targetVol: 0.35
            property bool targetMute: true

            prefinishMark.milliseconds: targetMarkMs
            pauseFadeDuration.milliseconds: targetPauseFadeMs
            stopFadeDuration.milliseconds: targetStopFadeMs
            streamName: "Declarative Stream"
            audioOutput.volume: targetVol
            audioOutput.muted: targetMute
        }
    }

    Component {
        id: ephemeralPlayerComponent
        DragonPlayer {
            source: TestFixtures.fixtureUrl("sample-3s.mp3")
            Component.onCompleted: play()
        }
    }

    Loader {
        id: ephemeralPlayerLoader
        active: false
        sourceComponent: ephemeralPlayerComponent
    }

    property var recordedTransitions: []

    Connections {
        target: boundPlayer
        function onPlaybackStateChanged(newState: int, oldState: int) {
            root.recordedTransitions.push([newState, oldState])
        }
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        stateContainer.state = ""
        boundPlayer.stop()
        boundPlayer.source = ""
        boundPlayer.streamName = ""
        boundPlayer.audioOutput.volume = 1.0
        boundPlayer.audioOutput.muted = false
        mockSlider.pressed = false
        root.recordedTransitions = []
        ephemeralPlayerLoader.active = false
    }

    function cleanup() {
        boundPlayer.stop()
        boundPlayer.source = ""
        ephemeralPlayerLoader.active = false
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_derivedBindingsAcrossLifecycle() {
        compare(boundPlayer.status, DragonPlayer.NoMedia)
        compare(boundPlayer.timeLabel, "0:00 / --:--")
        compare(boundPlayer.seekSliderEnabled, false)
        compare(boundPlayer.progress, 0.0)
        compare(boundPlayer.isPlaying, false)
        compare(boundPlayer.soundState, "audible")

        boundPlayer.audioOutput.muted = true
        compare(boundPlayer.soundState, "silent")
        boundPlayer.audioOutput.muted = false
        compare(boundPlayer.soundState, "audible")

        boundPlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(boundPlayer, "status", DragonPlayer.LoadedMedia)
        compare(boundPlayer.seekSliderEnabled, true)
        compare(boundPlayer.timeLabel, "0:00 / 0:03")

        boundPlayer.play()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.PlayingState)
        compare(boundPlayer.isPlaying, true)
        tryVerify(() => boundPlayer.progress > 0.0)

        boundPlayer.pause()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.PausedState)
        compare(boundPlayer.isPlaying, false)

        boundPlayer.stop()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.StoppedState)
        compare(boundPlayer.timeLabel, "0:00 / 0:03")
        compare(boundPlayer.progress, 0.0)

        boundPlayer.source = ""
        tryCompare(boundPlayer, "status", DragonPlayer.NoMedia)
        tryCompare(boundPlayer, "seekSliderEnabled", false)
        tryCompare(boundPlayer, "timeLabel", "0:00 / --:--")
    }

    function test_groupedPropertyBindings() {
        const p = createTemporaryObject(groupedPlayerComponent, root)
        verify(p !== null)
        compare(p.prefinishMark.milliseconds, 1750)
        compare(p.pauseFadeDuration.milliseconds, 250)
        compare(p.stopFadeDuration.milliseconds, 400)
        compare(p.streamName, "Declarative Stream")
        fuzzyCompare(p.audioOutput.volume, 0.35, 0.001)
        compare(p.audioOutput.muted, true)

        p.targetMarkMs = 3200
        p.targetPauseFadeMs = 600
        p.targetStopFadeMs = 900
        p.targetVol = 0.8
        p.targetMute = false

        compare(p.prefinishMark.milliseconds, 3200)
        fuzzyCompare(p.prefinishMark.seconds, 3.2, 0.0001)
        compare(p.pauseFadeDuration.milliseconds, 600)
        compare(p.stopFadeDuration.milliseconds, 900)
        fuzzyCompare(p.audioOutput.volume, 0.8, 0.001)
        compare(p.audioOutput.muted, false)
    }

    function test_twoWaySliderLoopSafety() {
        boundPlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(boundPlayer, "status", DragonPlayer.LoadedMedia)
        boundPlayer.play()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.PlayingState)

        mockSlider.pressed = true
        const frozenValue = mockSlider.value
        boundPlayer.position.milliseconds = 1500
        tryVerify(() => boundPlayer.position.milliseconds >= 1500)
        compare(mockSlider.value, frozenValue)

        // Release slider and verify tracking resumes with zero binding loop warnings.
        mockSlider.pressed = false
        tryVerify(() => mockSlider.value >= 1500)

        // Sweep volume slider to confirm float<->qreal conversion never loops.
        const vols = [0.1, 0.42, 0.73, 1.0, 0.0, 0.5]
        for (let i = 0; i < vols.length; ++i) {
            mockVolumeSlider.value = vols[i]
            fuzzyCompare(boundPlayer.audioOutput.volume, vols[i], 0.002)
            fuzzyCompare(mockVolumeSlider.value, boundPlayer.audioOutput.volume, 0.002)
        }
    }

    function test_imperativeOverrideAndQtBindingRestore() {
        boundPlayer.streamName = Qt.binding(() => host.title)
        compare(boundPlayer.streamName, "Initial Title")

        host.title = "Updated Title"
        compare(boundPlayer.streamName, "Updated Title")

        boundPlayer.streamName = "Override"
        host.title = "Ignored While Overridden"
        compare(boundPlayer.streamName, "Override")

        boundPlayer.streamName = Qt.binding(() => host.title)
        compare(boundPlayer.streamName, "Ignored While Overridden")
        host.title = "Restored Title"
        compare(boundPlayer.streamName, "Restored Title")
    }

    function test_statePropertyChanges() {
        compare(boundPlayer.audioOutput.volume, 1.0)
        compare(boundPlayer.streamName, "")

        stateContainer.state = "ducked"
        fuzzyCompare(boundPlayer.audioOutput.volume, 0.2, 0.001)
        compare(boundPlayer.audioOutput.muted, false)
        compare(boundPlayer.streamName, "Ducked")

        stateContainer.state = ""
        compare(boundPlayer.audioOutput.volume, 1.0)
        compare(boundPlayer.streamName, "")
    }

    function test_typedConnectionsTransitions() {
        boundPlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(boundPlayer, "status", DragonPlayer.LoadedMedia)

        boundPlayer.play()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.PlayingState)

        boundPlayer.pause()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.PausedState)

        boundPlayer.stop()
        tryCompare(boundPlayer, "playbackState", DragonPlayer.StoppedState)

        compare(root.recordedTransitions.length, 3)
        compare(root.recordedTransitions[0], [DragonPlayer.PlayingState, DragonPlayer.StoppedState])
        compare(root.recordedTransitions[1], [DragonPlayer.PausedState, DragonPlayer.PlayingState])
        compare(root.recordedTransitions[2], [DragonPlayer.StoppedState, DragonPlayer.PausedState])
    }

    function test_loaderTeardownAndGcOwnership() {
        for (let i = 0; i < 3; ++i) {
            ephemeralPlayerLoader.active = true
            verify(ephemeralPlayerLoader.item !== null)
            wait(20)
            ephemeralPlayerLoader.active = false
            tryCompare(ephemeralPlayerLoader, "item", null)
        }

        // Verify CppOwnership on boundPlayer.audioOutput across gc().
        let out = boundPlayer.audioOutput
        out.volume = 0.65
        out = null
        gc()
        verify(boundPlayer.audioOutput !== null)
        fuzzyCompare(boundPlayer.audioOutput.volume, 0.65, 0.001)
    }
}
