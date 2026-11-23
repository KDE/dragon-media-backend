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

        // Copy-on-write detach across QML properties.
        holder.optionsA = ({ crossfadeDuration: { milliseconds: 1500 } })
        holder.optionsB = holder.optionsA
        holder.optionsB.crossfadeDuration.milliseconds = 300
        compare(holder.optionsB.crossfadeDuration.milliseconds, 300)
        compare(holder.optionsA.crossfadeDuration.milliseconds, 1500)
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
