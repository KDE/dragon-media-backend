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
    name: "DragonCdTocReaderQml"

    property dragonCdToc emptyToc
    property dragonCdToc currentToc
    property string lastError: ""

    DragonCdTocReader {
        id: reader
        onTocReady: (toc) => {
            root.currentToc = toc
        }
        onFailed: (errorMessage) => {
            root.lastError = errorMessage
        }
    }

    DragonPlayer {
        id: cdPlayer
    }

    Repeater {
        id: trackRepeater
        model: root.currentToc.tracks
        delegate: Item {
            required property dragonCdTrack modelData
            readonly property int trackNo: modelData.number
            readonly property bool isAudio: modelData.audio
            readonly property int startFrame: modelData.startFrame
            readonly property int lengthFrames: modelData.lengthFrames
            readonly property string label: modelData.duration.formatted()
            readonly property url playUrl: modelData.url
        }
    }

    SignalSpy {
        id: tocSpy
        target: reader
        signalName: "tocReady"
    }

    SignalSpy {
        id: failedSpy
        target: reader
        signalName: "failed"
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        root.currentToc = root.emptyToc
        root.lastError = ""
        cdPlayer.stop()
        cdPlayer.source = ""
        tocSpy.clear()
        failedSpy.clear()
    }

    function cleanup() {
        cdPlayer.stop()
        cdPlayer.source = ""
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_instantiationAndOverloads() {
        verify(tocSpy.valid)
        verify(failedSpy.valid)
        compare(typeof reader.requestToc, "function")

        // 0-argument overload must be callable without JS argument-count errors.
        reader.requestToc()
        tryVerify(() => tocSpy.count + failedSpy.count >= 1, 5000)
    }

    function test_missingDiscReportsFailure() {
        reader.requestToc("/nonexistent/dragon_missing_disc.cue")
        tryCompare(failedSpy, "count", 1, 5000)
        verify(root.lastError.length > 0)
        compare(tocSpy.count, 0)
    }

    function test_mixedModeCueAndTrackPlayback() {
        if (!TestFixtures.hasCdSupport) {
            skip("libcdio not available")
        }

        const cuePath = TestFixtures.createMixedCdCue()
        verify(cuePath.length > 0)

        reader.requestToc(cuePath)
        tryCompare(tocSpy, "count", 1, 5000)
        compare(failedSpy.count, 0)

        verify(root.currentToc.device.length > 0)
        verify(root.currentToc.leadOutFrame > 150)
        compare(root.currentToc.discDuration.valid, true)
        compare(root.currentToc.tracks.length, 3)
        compare(trackRepeater.count, 3)

        const d0 = trackRepeater.itemAt(0)
        const d1 = trackRepeater.itemAt(1)
        const d2 = trackRepeater.itemAt(2)

        compare(d0.trackNo, 1)
        compare(d0.isAudio, true)
        verify(d0.startFrame >= 150)
        verify(d0.lengthFrames > 0)
        verify(d0.playUrl.toString().startsWith("audiocd:/"))
        verify(d0.label !== "--:--")

        compare(d1.trackNo, 2)
        compare(d1.isAudio, true)
        verify(d1.playUrl.toString().startsWith("audiocd:/"))

        compare(d2.trackNo, 3)
        compare(d2.isAudio, false)
        compare(d2.playUrl.toString(), "")

        cdPlayer.source = d0.playUrl
        tryCompare(cdPlayer, "status", DragonPlayer.LoadedMedia, 5000)
        compare(cdPlayer.seekable, true)
        compare(cdPlayer.duration.milliseconds, root.currentToc.tracks[0].duration.milliseconds)
    }
}
