// SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

pragma ComponentBehavior: Bound

import QtQml
import org.kde.dragonmediabackend

QtObject {
    id: root

    property dragonDuration durationValue: ({ milliseconds: 1200 })
    property dragonSourceOptions sourceOptions: ({ crossfadeDuration: { milliseconds: 500 } })
    property dragonIcyMetadata icyMetadata
    property dragonCdToc cdToc
    property dragonFftFrame fftFrame

    readonly property string formattedDuration: durationValue.formatted()
    readonly property bool durationKnown: durationValue.valid
    readonly property bool icyEmpty: icyMetadata.isNull
    readonly property int trackCount: cdToc.tracks.length
    readonly property real firstBar: fftFrame.bars.length > 0 ? fftFrame.bars[0] : 0
    readonly property real firstFrequency: fftFrame.frequencies.length > 0 ? fftFrame.frequencies[0] : 0
    readonly property string fftTimestampLabel: fftFrame.timestamp.formatted()

    readonly property DragonPlayer player: DragonPlayer {
        prefinishMark.milliseconds: 1500
        audioOutput.volume: 0.5
        audioOutput.muted: false
    }

    readonly property DragonSpectrumAnalyzer analyzer: DragonSpectrumAnalyzer {
        player: root.player
    }

    readonly property string playerTimeLabel: player.position.formatted() + " / " + player.duration.formatted()
    readonly property bool playerPlaying: player.playbackState === DragonPlayer.PlayingState
    readonly property real playerVolume: player.audioOutput.volume
    readonly property bool analyzerActive: analyzer.active

    function inspectTrack(track: dragonCdTrack): string {
        return track.number + ": " + track.duration.formatted()
    }
}
