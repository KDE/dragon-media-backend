/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.dragonmediabackend

Item {
    id: root

    required property DragonSpectrumAnalyzer analyzer
    property int historySize: 256
    property real minDb: -80.0
    property real maxDb: 0.0

    property int writeRow: 0
    property var pendingFrames: []
    property bool initialized: false
    property var rowImageData: null
    property var lutR: new Uint8Array(256)
    property var lutG: new Uint8Array(256)
    property var lutB: new Uint8Array(256)

    clip: true

    function clear(): void {
        root.pendingFrames = [];
        root.writeRow = 0;
        root.initialized = false;
        ringCanvas.requestPaint();
    }

    Component.onCompleted: {
        const viridis = [
            0xff440154, 0xff481567, 0xff482677, 0xff453781, 0xff404788,
            0xff39568c, 0xff33638d, 0xff2d708e, 0xff287d8e, 0xff238a8d,
            0xff1f968b, 0xff20a387, 0xff29af7f, 0xff3cbd72, 0xff55c667,
            0xff75d054, 0xff95d840, 0xffb8de29, 0xffdce319, 0xfffde725
        ];

        const r = new Uint8Array(256);
        const g = new Uint8Array(256);
        const b = new Uint8Array(256);

        for (let i = 0; i < 256; ++i) {
            const t = i / 255.0;
            const scaled = t * (viridis.length - 1);
            const idx = Math.min(Math.max(Math.floor(scaled), 0), viridis.length - 2);
            const factor = scaled - idx;

            const c1 = viridis[idx];
            const c2 = viridis[idx + 1];

            const r1 = (c1 >> 16) & 0xff;
            const g1 = (c1 >> 8) & 0xff;
            const b1 = c1 & 0xff;

            const r2 = (c2 >> 16) & 0xff;
            const g2 = (c2 >> 8) & 0xff;
            const b2 = c2 & 0xff;

            r[i] = Math.round(r1 + (r2 - r1) * factor);
            g[i] = Math.round(g1 + (g2 - g1) * factor);
            b[i] = Math.round(b1 + (b2 - b1) * factor);
        }

        root.lutR = r;
        root.lutG = g;
        root.lutB = b;
    }

    Connections {
        target: root.analyzer
        function onFrameReady(frame: dragonFftFrame): void {
            if (!root.visible || root.width <= 0 || root.height <= 0) {
                return;
            }
            const freqs = frame.frequencies;
            if (!freqs || freqs.length === 0) {
                return;
            }
            if (root.pendingFrames.length >= 8) {
                root.pendingFrames.shift();
            }
            root.pendingFrames.push(freqs);
            ringCanvas.requestPaint();
        }
    }

    Canvas {
        id: ringCanvas
        width: 512
        height: root.historySize
        renderTarget: Canvas.Image
        visible: true

        onPaint: {
            const ctx = getContext("2d");
            if (!ctx) {
                return;
            }
            if (!root.initialized) {
                ctx.fillStyle = "#000000";
                ctx.fillRect(0, 0, width, height);
                root.rowImageData = ctx.createImageData(512, 1);
                root.initialized = true;
            }

            if (root.pendingFrames.length === 0 || !root.rowImageData) {
                return;
            }

            const dbRange = Math.max(0.001, root.maxDb - root.minDb);
            const pixels = root.rowImageData.data;
            const frames = root.pendingFrames;
            root.pendingFrames = [];

            for (let f = 0; f < frames.length; ++f) {
                const freqs = frames[f];
                const count = Math.min(512, freqs.length);
                for (let x = 0; x < count; ++x) {
                    const t = Math.max(0.0, Math.min(1.0, (freqs[x] - root.minDb) / dbRange));
                    const idx = (t * 255) | 0;
                    const p = x * 4;
                    pixels[p] = root.lutR[idx];
                    pixels[p + 1] = root.lutG[idx];
                    pixels[p + 2] = root.lutB[idx];
                    pixels[p + 3] = 255;
                }
                for (let x = count; x < 512; ++x) {
                    const p = x * 4;
                    pixels[p] = 0;
                    pixels[p + 1] = 0;
                    pixels[p + 2] = 0;
                    pixels[p + 3] = 255;
                }
                ctx.putImageData(root.rowImageData, 0, root.writeRow, 0, 0, 512, 1);
                root.writeRow = (root.writeRow + 1) % root.historySize;
            }
        }
    }

    ShaderEffectSource {
        id: topSlice
        x: 0
        y: 0
        width: root.width
        height: root.height * (root.historySize - root.writeRow) / root.historySize
        visible: root.writeRow < root.historySize
        sourceItem: ringCanvas
        sourceRect: Qt.rect(0, root.writeRow, 512, root.historySize - root.writeRow)
        hideSource: true
        live: true
        smooth: true
    }

    ShaderEffectSource {
        id: bottomSlice
        x: 0
        y: topSlice.height
        width: root.width
        height: root.height - topSlice.height
        visible: root.writeRow > 0
        sourceItem: ringCanvas
        sourceRect: Qt.rect(0, 0, 512, root.writeRow)
        hideSource: false
        live: true
        smooth: true
    }
}
