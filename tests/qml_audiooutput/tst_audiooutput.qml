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
    name: "DragonAudioOutputQml"

    Component {
        id: playerComponent
        DragonPlayer { }
    }

    Component {
        id: spyComponent
        SignalSpy { }
    }

    function init() {
        TestFixtures.clearQmlWarnings()
    }

    function cleanup() {
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function expectedBackend(): int {
        if (TestFixtures.audioSinkEnv === "dragonpipewireaudiosink") {
            return DragonAudioOutput.PipeWire
        }
        if (TestFixtures.audioSinkEnv === "dragonpulseaudiosink") {
            return DragonAudioOutput.PulseAudio
        }
        if (TestFixtures.audioSinkEnv === "dragonsdlaudiosink") {
            return DragonAudioOutput.SDL
        }
        return DragonAudioOutput.Null
    }

    function test_audioOutputDefaults() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        const out = player.audioOutput
        verify(out !== null)
        compare(out.volume, 1.0)
        compare(out.muted, false)
        if (TestFixtures.audioSinkEnv.length > 0) {
            compare(out.backend, root.expectedBackend())
        }
    }

    function test_volumeAndMutedSignals() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        const out = player.audioOutput
        const volumeSpy = createTemporaryObject(spyComponent, root, {
            target: out,
            signalName: "volumeChanged"
        })
        const mutedSpy = createTemporaryObject(spyComponent, root, {
            target: out,
            signalName: "mutedChanged"
        })

        out.volume = 0.42
        fuzzyCompare(out.volume, 0.42, 0.001)
        compare(volumeSpy.count, 1)

        out.muted = true
        compare(out.muted, true)
        compare(mutedSpy.count, 1)
        fuzzyCompare(out.volume, 0.42, 0.001)

        out.muted = false
        compare(out.muted, false)
        compare(mutedSpy.count, 2)
    }

    function test_volumeClampingNonFiniteAndDeadZone() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        const out = player.audioOutput
        const volumeSpy = createTemporaryObject(spyComponent, root, {
            target: out,
            signalName: "volumeChanged"
        })

        out.volume = 1.5
        compare(out.volume, 1.0)
        // Initial volume is already 1.0, so clamping to 1.0 is within dead zone.
        compare(volumeSpy.count, 0)

        out.volume = -0.25
        compare(out.volume, 0.0)
        compare(volumeSpy.count, 1)

        out.volume = 0.6
        fuzzyCompare(out.volume, 0.6, 0.001)
        compare(volumeSpy.count, 2)

        // NaN and ±Infinity must be ignored without poisoning m_volume or emitting.
        out.volume = NaN
        fuzzyCompare(out.volume, 0.6, 0.001)
        compare(volumeSpy.count, 2)

        out.volume = Infinity
        fuzzyCompare(out.volume, 0.6, 0.001)
        compare(volumeSpy.count, 2)

        out.volume = -Infinity
        fuzzyCompare(out.volume, 0.6, 0.001)
        compare(volumeSpy.count, 2)

        // Sub-epsilon (< 0.001) nudge must not spam volumeChanged.
        out.volume = out.volume + 0.0001
        compare(volumeSpy.count, 2)
    }

    function test_multiInstanceOutputs() {
        const p1 = createTemporaryObject(playerComponent, root)
        const p2 = createTemporaryObject(playerComponent, root)
        verify(p1 !== null && p2 !== null)

        p1.audioOutput.volume = 0.25
        p1.audioOutput.muted = true
        p2.audioOutput.volume = 0.75
        p2.audioOutput.muted = false

        p1.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        p2.source = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        tryCompare(p1, "status", DragonPlayer.LoadedMedia)
        tryCompare(p2, "status", DragonPlayer.LoadedMedia)

        p1.play()
        p2.play()
        tryCompare(p1, "playbackState", DragonPlayer.PlayingState)
        tryCompare(p2, "playbackState", DragonPlayer.PlayingState)

        fuzzyCompare(p1.audioOutput.volume, 0.25, 0.002)
        compare(p1.audioOutput.muted, true)
        fuzzyCompare(p2.audioOutput.volume, 0.75, 0.002)
        compare(p2.audioOutput.muted, false)

        // Destroying one player must leave the second player and its sink operational.
        p1.destroy()
        wait(50)

        p2.audioOutput.volume = 0.5
        fuzzyCompare(p2.audioOutput.volume, 0.5, 0.002)
        compare(p2.playbackState, DragonPlayer.PlayingState)
        p2.stop()
        tryCompare(p2, "playbackState", DragonPlayer.StoppedState)
    }

    function test_uncreatableType() {
        let audioOutputError = false
        try {
            Qt.createQmlObject(`
                import org.kde.dragonmediabackend
                DragonAudioOutput { }
            `, root)
        } catch (e) {
            audioOutputError = true
        }
        verify(audioOutputError, "DragonAudioOutput must not be directly creatable in QML")
    }
}
