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
    name: "DragonPlayerQml"

    Component {
        id: playerComponent
        DragonPlayer { }
    }

    Component {
        id: spyComponent
        SignalSpy { }
    }

    Component {
        id: gaplessPlayerComponent
        DragonPlayer {
            prefinishMark.milliseconds: 2500
            readonly property bool hasNext: nextSource.toString().length > 0
            property bool startedPlaying: false
            property bool sawStoppedDuringPlay: false
            property bool track2Queued: false

            onAboutToFinish: {
                if (!track2Queued) {
                    track2Queued = true
                    nextSource = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
                }
            }

            onPlaybackStateChanged: (newState, oldState) => {
                if (newState === DragonPlayer.PlayingState) {
                    startedPlaying = true
                } else if (startedPlaying && newState === DragonPlayer.StoppedState) {
                    sawStoppedDuringPlay = true
                }
            }
        }
    }

    DragonPlayer {
        id: livePlayer
        readonly property url trackedSource: source
        readonly property int boundPositionMs: position.milliseconds
        readonly property string boundPositionText: position.formatted()
        readonly property string boundDurationText: duration.formatted()
    }

    property dragonIcyMetadata emptyIcy
    property dragonIcyMetadata receivedIcy
    property int icyEmitCount: 0
    property var receivedTitles: []

    readonly property real boundBufferProgress: livePlayer.bufferProgress
    readonly property string boundIcyTitle: receivedIcy.streamTitle
    readonly property string boundErrorString: livePlayer.errorString

    Connections {
        target: livePlayer
        function onCurrentPlayingForRadiosChanged(metadata: dragonIcyMetadata) {
            root.receivedIcy = metadata
            root.icyEmitCount += 1
            root.receivedTitles.push(metadata.streamTitle)
        }
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        livePlayer.stop()
        livePlayer.source = ""
        root.receivedIcy = root.emptyIcy
        root.icyEmitCount = 0
        root.receivedTitles = []
    }

    function cleanup() {
        livePlayer.stop()
        livePlayer.source = ""
        TestFixtures.stopMockIcyStream()
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_defaults() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        compare(player.source, "")
        compare(player.nextSource, "")
        compare(player.playbackState, DragonPlayer.StoppedState)
        compare(player.status, DragonPlayer.NoMedia)
        compare(player.error, DragonPlayer.NoError)
        compare(player.errorString, "")
        compare(player.seekable, false)
        compare(player.bufferProgress, 1.0)
        compare(player.streamName, "")
        verify(player.audioOutput !== null)

        compare(player.position.milliseconds, 0)
        compare(player.position.seconds, 0)
        compare(player.pauseFadeDuration.milliseconds, 0)
        compare(player.stopFadeDuration.milliseconds, 0)
        compare(player.duration.valid, false)
        compare(player.duration.milliseconds, 0)
        compare(player.duration.formatted(), "--:--")
    }

    function test_enumsExposed() {
        compare(DragonPlayer.StoppedState, 0)
        compare(DragonPlayer.PlayingState, 1)
        compare(DragonPlayer.PausedState, 2)

        verify(DragonPlayer.NoMedia !== DragonPlayer.LoadingMedia)
        verify(DragonPlayer.LoadedMedia !== DragonPlayer.BufferingMedia)
        verify(DragonPlayer.StalledMedia !== DragonPlayer.BufferedMedia)
        verify(DragonPlayer.EndOfMedia !== DragonPlayer.InvalidMedia)

        compare(DragonPlayer.NoError, 0)
        verify(DragonPlayer.ResourceError !== DragonPlayer.FormatError)
        verify(DragonPlayer.NetworkError !== DragonPlayer.AccessDenied)
    }

    function test_propertyBindingsAndSignals() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        const sourceSpy = createTemporaryObject(spyComponent, root, {
            target: player,
            signalName: "sourceChanged"
        })
        const nextSourceSpy = createTemporaryObject(spyComponent, root, {
            target: player,
            signalName: "nextSourceChanged"
        })
        const streamNameSpy = createTemporaryObject(spyComponent, root, {
            target: player,
            signalName: "streamNameChanged"
        })
        const prefinishSpy = createTemporaryObject(spyComponent, root, {
            target: player,
            signalName: "prefinishMarkChanged"
        })

        player.streamName = "Elisa Radio"
        compare(player.streamName, "Elisa Radio")
        compare(streamNameSpy.count, 1)

        player.prefinishMark.milliseconds = 2500
        compare(player.prefinishMark.milliseconds, 2500)
        compare(player.prefinishMark.seconds, 2.5)
        compare(player.prefinishMark.valid, true)
        compare(prefinishSpy.count, 1)

        player.nextSource = "file:///tmp/next_track.flac"
        compare(player.nextSource.toString(), "file:///tmp/next_track.flac")
        compare(nextSourceSpy.count, 1)

        player.source = "file:///tmp/current_track.flac"
        compare(player.source.toString(), "file:///tmp/current_track.flac")
        compare(sourceSpy.count, 1)

        player.source = ""
        compare(player.source.toString(), "")
        compare(sourceSpy.count, 2)
    }

    function test_transportWithoutSourceIsSafe() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        player.play()
        compare(player.playbackState, DragonPlayer.StoppedState)

        player.pause()
        compare(player.playbackState, DragonPlayer.StoppedState)

        player.stop()
        compare(player.playbackState, DragonPlayer.StoppedState)
    }

    function test_urlCoercionMatrix() {
        const expected = TestFixtures.fixtureUrl("sample-3s.mp3")

        livePlayer.source = expected
        compare(livePlayer.trackedSource, expected)
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia)

        livePlayer.source = ""
        tryCompare(livePlayer, "status", DragonPlayer.NoMedia)
        compare(livePlayer.trackedSource.toString(), "")

        // String auto-coerced to QUrl
        livePlayer.source = expected.toString()
        compare(livePlayer.trackedSource.toString(), expected.toString())
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia)

        livePlayer.source = Qt.url("")
        tryCompare(livePlayer, "status", DragonPlayer.NoMedia)

        // Relative URL resolved against this .qml file
        const resolved = Qt.resolvedUrl("../fixtures/sample-3s.mp3")
        livePlayer.source = resolved
        compare(livePlayer.trackedSource.toString(), resolved.toString())
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia)
    }

    function test_livePlaybackSeekingAndEndRecovery() {
        livePlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia)
        compare(livePlayer.duration.valid, true)
        verify(livePlayer.duration.milliseconds > 2500)
        compare(livePlayer.seekable, true)

        livePlayer.play()
        tryCompare(livePlayer, "playbackState", DragonPlayer.PlayingState)
        tryVerify(() => livePlayer.boundPositionMs > 0)

        livePlayer.pause()
        tryCompare(livePlayer, "playbackState", DragonPlayer.PausedState)

        livePlayer.position.milliseconds = 1500
        tryVerify(() => livePlayer.boundPositionMs >= 1500)

        livePlayer.position.seconds = 0.2
        tryVerify(() => livePlayer.boundPositionMs >= 150 && livePlayer.boundPositionMs < 500)
        compare(livePlayer.boundPositionText, "0:00")

        // Seek near end, play to EndOfMedia, then seek back to 0 to recover LoadedMedia.
        livePlayer.position.milliseconds = livePlayer.duration.milliseconds - 150
        livePlayer.play()
        tryCompare(livePlayer, "status", DragonPlayer.EndOfMedia, 5000)

        livePlayer.position.milliseconds = 0
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia, 5000)
        compare(livePlayer.boundPositionMs, 0)
    }

    function test_declarativeGaplessHandoff() {
        const gaplessPlayer = createTemporaryObject(gaplessPlayerComponent, root)
        verify(gaplessPlayer !== null)

        const trackChangedSpy = createTemporaryObject(spyComponent, root, {
            target: gaplessPlayer,
            signalName: "trackChanged"
        })

        gaplessPlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(gaplessPlayer, "status", DragonPlayer.LoadedMedia)
        gaplessPlayer.play()
        tryCompare(gaplessPlayer, "playbackState", DragonPlayer.PlayingState)

        tryVerify(() => gaplessPlayer.hasNext, 5000)
        tryVerify(() => trackChangedSpy.count >= 1, 6000)
        compare(gaplessPlayer.source, TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg"))
        compare(gaplessPlayer.hasNext, false)
        compare(gaplessPlayer.sawStoppedDuringPlay, false)

        gaplessPlayer.stop()
    }

    function test_setSourceOverloadsAndCrossfade() {
        livePlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia)
        livePlayer.play()
        tryCompare(livePlayer, "playbackState", DragonPlayer.PlayingState)

        // 2-argument setSource with structured dragonSourceOptions literal
        const nextUrl = TestFixtures.fixtureUrl("gs-3s-2c-44100hz.ogg")
        livePlayer.setSource(nextUrl, { crossfadeDuration: { milliseconds: 250 } })
        compare(livePlayer.trackedSource, nextUrl)
        compare(livePlayer.playbackState, DragonPlayer.PlayingState)
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia, 5000)

        const firstUrl = TestFixtures.fixtureUrl("sample-3s.mp3")
        livePlayer.setSource(firstUrl)
        compare(livePlayer.trackedSource, firstUrl)
    }

    function test_liveMockIcyStream() {
        const icyUrl = TestFixtures.startMockIcyStream("DJ Test - Track One", "https://radio.example/live")
        verify(icyUrl.toString().length > 0)

        livePlayer.source = icyUrl
        livePlayer.play()

        tryVerify(() => root.icyEmitCount >= 1, 5000)
        compare(livePlayer.seekable, false)
        compare(livePlayer.duration.valid, false)
        compare(livePlayer.boundDurationText, "--:--")
        compare(root.receivedIcy.isNull, false)
        compare(root.receivedIcy.streamTitle, "DJ Test - Track One")
        compare(root.receivedIcy.streamUrl, "https://radio.example/live")
    }

    function test_invalidLocalFileReportsError() {
        const player = createTemporaryObject(playerComponent, root)
        verify(player !== null)

        const errorSpy = createTemporaryObject(spyComponent, root, {
            target: player,
            signalName: "errorChanged"
        })

        player.source = "file:///nonexistent_dragon_test_path/missing.mp3"
        tryCompare(player, "status", DragonPlayer.InvalidMedia, 5000)
        verify(player.error !== DragonPlayer.NoError)
        verify(errorSpy.count >= 1)
    }

    function test_customIcyFields() {
        const icyUrl = TestFixtures.startMockIcyStream(
            "DJ Fields - Track One",
            "https://radio.example/live",
            ({ genre: "Jazz", bitrate: "128" }))
        verify(icyUrl.toString().length > 0)

        livePlayer.source = icyUrl
        livePlayer.play()

        tryVerify(() => root.icyEmitCount >= 1, 5000)
        compare(root.receivedIcy.isNull, false)
        compare(root.receivedIcy.streamTitle, "DJ Fields - Track One")

        // Non-empty custom fields reach QML as a JS object via QVariantMap
        compare(root.receivedIcy.customFields["genre"], "Jazz")
        compare(root.receivedIcy.customFields["bitrate"], "128")
        compare(Object.keys(root.receivedIcy.customFields).length, 2)

        // Every later block repeats the same fields, so deduplication keeps it one emission
        wait(400)
        compare(root.icyEmitCount, 1)
    }

    function test_repeatedIcyMetadataUpdates() {
        const icyUrl = TestFixtures.startMockIcySequence([
            ({ title: "Take 1", url: "https://radio.example/t1" }),
            ({ title: "Take 2", url: "https://radio.example/t2" }),
            ({ title: "Take 2", url: "https://radio.example/t2" }),
            ({ title: "Take 3", url: "https://radio.example/t3" })
        ])
        verify(icyUrl.toString().length > 0)

        livePlayer.source = icyUrl
        livePlayer.play()

        tryVerify(() => root.icyEmitCount >= 3, 8000)
        compare(root.receivedTitles[0], "Take 1")
        compare(root.receivedTitles[1], "Take 2")
        compare(root.receivedTitles[2], "Take 3")
        // The duplicated "Take 2" block is deduplicated: exactly three updates total,
        // because every block after the fourth repeats "Take 3".
        compare(root.icyEmitCount, 3)

        // Each update reassigns the same dragonIcyMetadata property, and the
        // binding on its streamTitle tracks the latest emission.
        compare(root.receivedIcy.streamTitle, "Take 3")
        compare(root.boundIcyTitle, "Take 3")
    }

    function test_errorStringReactivity() {
        compare(root.boundErrorString, "")

        livePlayer.source = "file:///nonexistent_dragon_test_path/missing.mp3"
        tryCompare(livePlayer, "status", DragonPlayer.InvalidMedia, 5000)
        verify(livePlayer.error !== DragonPlayer.NoError)
        tryVerify(() => root.boundErrorString.length > 0, 5000)

        // A succeeding reload clears the error string through the shared NOTIFY
        livePlayer.source = TestFixtures.fixtureUrl("sample-3s.mp3")
        tryCompare(livePlayer, "status", DragonPlayer.LoadedMedia, 5000)
        compare(root.boundErrorString, "")
        compare(livePlayer.error, DragonPlayer.NoError)
    }

    function test_bufferProgressReactivity() {
        // A headers-only answer leaves the stream waiting for the body,
        // between the "headers received" and "bytes received" steps of
        // BufferProgress (the header bytes themselves nudge the counter).
        const icyUrl = TestFixtures.startStalledIcyStream("Buffering DJ")
        verify(icyUrl.toString().length > 0)

        livePlayer.source = icyUrl
        tryVerify(() => root.boundBufferProgress > 0.48 && root.boundBufferProgress < 0.56, 10000)
        const stalledProgress = root.boundBufferProgress

        // The withheld body moves the bound property again.
        TestFixtures.releaseStalledIcyBody()
        tryVerify(() => root.boundBufferProgress > stalledProgress + 0.05, 15000)

        livePlayer.stop()
    }
}
