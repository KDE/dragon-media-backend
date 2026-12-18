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
    name: "DragonValueTypesQml"

    DragonPlayer {
        id: player
    }

    QtObject {
        id: holder
        property dragonSourceOptions sourceOptions
        property dragonSourceOptions optionsA
        property dragonSourceOptions optionsB
        property dragonIcyMetadata emptyIcy
        property dragonIcyMetadata icyMetadata
        property dragonIcyMetadata icyCopy

        readonly property string crossfadeLabel: sourceOptions.crossfadeDuration.formatted()
        readonly property string displayTitle: icyMetadata.isNull ? "Unknown" : icyMetadata.streamTitle
    }

    function acceptOptions(opts: dragonSourceOptions): int {
        return opts.crossfadeDuration.milliseconds
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        holder.sourceOptions = ({})
        holder.optionsA = ({})
        holder.optionsB = ({})
        holder.icyMetadata = holder.emptyIcy
        holder.icyCopy = holder.emptyIcy
        player.source = ""
    }

    function cleanup() {
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_dragonSourceOptions() {
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 0)
        compare(holder.sourceOptions.crossfadeDuration.valid, true)
        compare(holder.crossfadeLabel, "0:00")

        // Structured value literal creation (QML_STRUCTURED_VALUE).
        compare(root.acceptOptions({ crossfadeDuration: { milliseconds: 1500 } }), 1500)
        compare(root.acceptOptions({ crossfadeDuration: { seconds: 1.5 } }), 1500)

        player.setSource(TestFixtures.fixtureUrl("sample-3s.mp3"), { crossfadeDuration: { milliseconds: 750 } })
        compare(player.source, TestFixtures.fixtureUrl("sample-3s.mp3"))

        // Reactive binding updates on grouped write-back and whole-value reassignment.
        holder.sourceOptions.crossfadeDuration.milliseconds = 5000
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 5000)
        compare(holder.crossfadeLabel, "0:05")

        holder.sourceOptions = ({ crossfadeDuration: { seconds: 3 } })
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 3000)
        compare(holder.crossfadeLabel, "0:03")

        holder.sourceOptions.crossfadeDuration.milliseconds = -500
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 0)
        compare(holder.sourceOptions.crossfadeDuration.seconds, 0)

        // Upper-bound clamping (> 65535 ms -> 65535 ms).
        holder.sourceOptions.crossfadeDuration.milliseconds = 100000
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 65535)

        // Copy-on-write detach across QML properties.
        holder.optionsA = ({ crossfadeDuration: { milliseconds: 1500 } })
        holder.optionsB = holder.optionsA
        holder.optionsB.crossfadeDuration.milliseconds = 300
        compare(holder.optionsB.crossfadeDuration.milliseconds, 300)
        compare(holder.optionsA.crossfadeDuration.milliseconds, 1500)

        // ReplayGain tags defaults.
        holder.sourceOptions = ({})
        compare(holder.sourceOptions.replayGain.empty, true)
        verify(Number.isNaN(holder.sourceOptions.replayGain.trackGainDb))
        verify(Number.isNaN(holder.sourceOptions.replayGain.trackPeak))
        verify(Number.isNaN(holder.sourceOptions.replayGain.albumGainDb))
        verify(Number.isNaN(holder.sourceOptions.replayGain.albumPeak))

        // Nested ReplayGain structured value construction.
        holder.sourceOptions = ({
            crossfadeDuration: { milliseconds: 1200 },
            replayGain: {
                trackGainDb: -7.42,
                trackPeak: 0.988553,
                albumGainDb: -6.80,
                albumPeak: 1.0
            }
        })
        compare(holder.sourceOptions.crossfadeDuration.milliseconds, 1200)
        compare(holder.sourceOptions.replayGain.empty, false)
        fuzzyCompare(holder.sourceOptions.replayGain.trackGainDb, -7.42, 1e-6)
        fuzzyCompare(holder.sourceOptions.replayGain.trackPeak, 0.988553, 1e-6)
        fuzzyCompare(holder.sourceOptions.replayGain.albumGainDb, -6.80, 1e-6)
        fuzzyCompare(holder.sourceOptions.replayGain.albumPeak, 1.0, 1e-6)

        // Nested write-back and undefined -> unset round-trip.
        holder.sourceOptions.replayGain.trackGainDb = undefined
        holder.sourceOptions.replayGain.trackPeak = undefined
        holder.sourceOptions.replayGain.albumGainDb = undefined
        holder.sourceOptions.replayGain.albumPeak = undefined
        compare(holder.sourceOptions.replayGain.empty, true)
        verify(Number.isNaN(holder.sourceOptions.replayGain.trackGainDb))
        verify(Number.isNaN(holder.sourceOptions.replayGain.trackPeak))
        verify(Number.isNaN(holder.sourceOptions.replayGain.albumGainDb))
        verify(Number.isNaN(holder.sourceOptions.replayGain.albumPeak))

        // Player-wide DragonReplayGain grouped property.
        compare(player.replayGain.mode, DragonReplayGain.Off)
        compare(player.replayGain.preampDb, 0.0)
        compare(player.replayGain.fallbackGainDb, 0.0)
        compare(player.replayGain.preventClipping, true)

        player.replayGain.mode = DragonReplayGain.Album
        player.replayGain.preampDb = 1.5
        player.replayGain.fallbackGainDb = -3.0
        player.replayGain.preventClipping = false
        compare(player.replayGain.mode, DragonReplayGain.Album)
        fuzzyCompare(player.replayGain.preampDb, 1.5, 1e-6)
        fuzzyCompare(player.replayGain.fallbackGainDb, -3.0, 1e-6)
        compare(player.replayGain.preventClipping, false)

        player.replayGain.mode = DragonReplayGain.Off
        player.replayGain.preampDb = 0.0
        player.replayGain.fallbackGainDb = 0.0
        player.replayGain.preventClipping = true

        // Passing ReplayGain tags to setSource and setNextSource.
        player.setNextSource(TestFixtures.fixtureUrl("sample-3s.mp3"), {
            replayGain: {
                trackGainDb: -6.0,
                trackPeak: 0.9
            }
        })
        compare(player.nextSource, TestFixtures.fixtureUrl("sample-3s.mp3"))
    }

    function test_dragonIcyMetadata() {
        compare(holder.icyMetadata.isNull, true)
        compare(holder.displayTitle, "Unknown")
        compare(holder.icyMetadata.streamTitle, "")
        compare(holder.icyMetadata.streamUrl, "")

        // Reactive binding on isNull updates when streamTitle is mutated.
        holder.icyMetadata.streamTitle = "Artist - Song"
        holder.icyMetadata.streamUrl = "https://example.org/stream"
        compare(holder.icyMetadata.isNull, false)
        compare(holder.displayTitle, "Artist - Song")
        compare(holder.icyMetadata.streamUrl, "https://example.org/stream")

        // Copy-on-write detach between two dragonIcyMetadata properties.
        holder.icyCopy = holder.icyMetadata
        holder.icyCopy.streamTitle = "Other - Song"
        compare(holder.icyCopy.streamTitle, "Other - Song")
        compare(holder.icyMetadata.streamTitle, "Artist - Song")

        // Custom ICY fields exposed to QML JS as a map.
        compare(holder.icyMetadata.customFields["missing"], undefined)
        compare(Object.keys(holder.icyMetadata.customFields), [])
    }
}
