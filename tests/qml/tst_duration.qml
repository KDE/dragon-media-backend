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
    name: "DragonDurationQml"

    property dragonDuration standalone
    readonly property bool standaloneIsKnown: root.standalone.valid
    readonly property string standaloneFormatted: root.standalone.formatted()

    DragonPlayer {
        id: player
    }

    SignalSpy {
        id: prefinishMarkSpy
        target: player
        signalName: "prefinishMarkChanged"
    }

    function init() {
        TestFixtures.clearQmlWarnings()
        root.standalone = ({})
        player.prefinishMark.milliseconds = 0
        prefinishMarkSpy.clear()
    }

    function cleanup() {
        compare(TestFixtures.takeQmlWarnings(), [])
    }

    function test_defaultInvalidVsValidZero() {
        compare(root.standalone.valid, false)
        compare(root.standalone.milliseconds, 0)
        compare(root.standalone.seconds, 0)
        compare(root.standalone.formatted(), "--:--")
        compare(root.standaloneIsKnown, false)
        compare(root.standaloneFormatted, "--:--")

        compare(player.duration.valid, false)
        compare(player.duration.milliseconds, 0)
        compare(player.duration.formatted(), "--:--")

        compare(player.position.valid, true)
        compare(player.position.milliseconds, 0)
        compare(player.position.formatted(), "0:00")

        root.standalone.milliseconds = 0
        compare(root.standalone.valid, true)
        compare(root.standalone.formatted(), "0:00")
        compare(root.standaloneIsKnown, true)
        compare(root.standaloneFormatted, "0:00")
    }

    function test_groupedWriteBackAndDeduplication() {
        player.prefinishMark.milliseconds = 1234
        compare(prefinishMarkSpy.count, 1)
        compare(player.prefinishMark.milliseconds, 1234)
        compare(player.prefinishMark.seconds, 1.234)
        compare(player.prefinishMark.valid, true)

        // Writing the exact same value must not emit a duplicate signal.
        player.prefinishMark.milliseconds = 1234
        compare(prefinishMarkSpy.count, 1)

        player.prefinishMark.seconds = 2.5
        compare(prefinishMarkSpy.count, 2)
        compare(player.prefinishMark.milliseconds, 2500)

        let otherDuration = root.standalone
        otherDuration.milliseconds = 900
        player.prefinishMark = otherDuration
        compare(prefinishMarkSpy.count, 3)
        compare(player.prefinishMark.milliseconds, 900)

        player.prefinishMark = ({ milliseconds: 750 })
        compare(prefinishMarkSpy.count, 4)
        compare(player.prefinishMark.milliseconds, 750)
    }

    function test_valueTypeCopyIsolation() {
        player.prefinishMark.milliseconds = 4200
        root.standalone = player.prefinishMark
        root.standalone.milliseconds = 99999
        compare(root.standalone.milliseconds, 99999)
        compare(player.prefinishMark.milliseconds, 4200)
    }

    function test_signalArgumentsAreLiveValueTypes() {
        player.prefinishMark.milliseconds = 1234
        compare(prefinishMarkSpy.count, 1)
        const argument = prefinishMarkSpy.signalArguments[0][0]
        compare(argument.milliseconds, 1234)
        compare(argument.valid, true)
        compare(argument.formatted(), "0:01")
    }

    function test_numberAssignment() {
        player.prefinishMark = 750
        compare(player.prefinishMark.milliseconds, 750)
        compare(player.prefinishMark.valid, true)
        compare(player.prefinishMark.formatted(), "0:01")
        compare(prefinishMarkSpy.count, 1)
    }

    function test_numericEdgeCases() {
        root.standalone.milliseconds = 5000
        compare(root.standalone.valid, true)

        root.standalone.seconds = NaN
        compare(root.standalone.valid, false)
        compare(root.standalone.milliseconds, 0)
        compare(root.standalone.formatted(), "--:--")

        root.standalone.milliseconds = 5000
        root.standalone.seconds = Infinity
        compare(root.standalone.valid, false)
        compare(root.standalone.formatted(), "--:--")

        root.standalone.milliseconds = 5000
        root.standalone.seconds = -Infinity
        compare(root.standalone.valid, false)
        compare(root.standalone.formatted(), "--:--")

        // Writing NaN to player.prefinishMark converts invalid -> 0ms safely.
        player.prefinishMark.milliseconds = 1500
        player.prefinishMark.seconds = NaN
        compare(player.prefinishMark.milliseconds, 0)
        compare(player.prefinishMark.valid, true)

        root.standalone.milliseconds = -500
        compare(root.standalone.formatted(), "--:--")

        const cases = [
            { ms: 0, text: "0:00" },
            { ms: 5000, text: "0:05" },
            { ms: 221000, text: "3:41" },
            { ms: 3599000, text: "59:59" },
            { ms: 3600000, text: "1:00:00" },
            { ms: 3661000, text: "1:01:01" }
        ]
        for (let i = 0; i < cases.length; ++i) {
            root.standalone.milliseconds = cases[i].ms
            compare(root.standalone.formatted(), cases[i].text)
        }

        // > INT32_MAX (1,000 hours) preserves 64-bit integer precision in QML JS.
        root.standalone.milliseconds = 3600000000
        compare(root.standalone.milliseconds, 3600000000)
        compare(root.standalone.seconds, 3600000.0)
    }
}
