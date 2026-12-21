// SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

pragma ComponentBehavior: Bound

import QtQml
import org.kde.dragonmediabackend

QtObject {
    id: root

    property dragonDuration durationValue: ({ milliseconds: 1200 })
    property dragonReplayGainTags replayGainTags: ({
        trackGainDb: -7.42,
        trackPeak: 0.988553,
        albumGainDb: -6.80,
        albumPeak: 1.0
    })
    property dragonSourceOptions sourceOptions: ({
        crossfadeDuration: { milliseconds: 500 },
        replayGain: {
            trackGainDb: -7.42,
            trackPeak: 0.988553,
            albumGainDb: -6.80,
            albumPeak: 1.0
        }
    })
    property dragonIcyMetadata icyMetadata
    property dragonCdToc cdToc
    property dragonFftFrame fftFrame

    readonly property bool replayGainTagsEmpty: replayGainTags.empty
    readonly property real replayGainTrackDb: sourceOptions.replayGain.trackGainDb
    readonly property real replayGainTrackPeak: sourceOptions.replayGain.trackPeak
    readonly property string formattedDuration: durationValue.formatted()
    readonly property bool durationKnown: durationValue.valid
    readonly property bool icyEmpty: icyMetadata.isNull
    readonly property int trackCount: cdToc.tracks.length
    readonly property real firstBar: fftFrame.bars.length > 0 ? fftFrame.bars[0] : 0
    readonly property real firstFrequency: fftFrame.frequencies.length > 0 ? fftFrame.frequencies[0] : 0
    readonly property string fftTimestampLabel: fftFrame.timestamp.formatted()

    readonly property DragonPlayer player: DragonPlayer {
        prefinishMark.milliseconds: 1500
        pauseFadeDuration.milliseconds: 250
        stopFadeDuration.milliseconds: 400
        audioOutput.volume: 0.5
        audioOutput.muted: false
        replayGain.mode: DragonReplayGain.Album
        replayGain.preampDb: 0.0
        replayGain.fallbackGainDb: -3.0
        replayGain.preventClipping: true
    }

    readonly property DragonSpectrumAnalyzer analyzer: DragonSpectrumAnalyzer {
        player: root.player
    }

    readonly property string playerTimeLabel: player.position.formatted() + " / " + player.duration.formatted()
    readonly property bool playerPlaying: player.playbackState === DragonPlayer.PlayingState
    readonly property real playerVolume: player.audioOutput.volume
    readonly property bool replayGainAlbumActive: player.replayGain.mode === DragonReplayGain.Album
    readonly property real replayGainPreamp: player.replayGain.preampDb
    readonly property real replayGainFallback: player.replayGain.fallbackGainDb
    readonly property bool replayGainClippingProtected: player.replayGain.preventClipping
    readonly property bool analyzerActive: analyzer.active

    function inspectTrack(track: dragonCdTrack): string {
        return track.number + ": " + track.duration.formatted()
    }
}
