/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <QWidget>
#include <array>
#include <span>

class DragonVisualizer : public QWidget
{
    Q_OBJECT

public:
    explicit DragonVisualizer(QWidget *parent = nullptr);
    ~DragonVisualizer() override;

    static constexpr int PreferredHeight = 120;

public Q_SLOTS:

    void updateBarData(std::span<const float> barData);
    void updateStereoBarData(std::span<const float> leftBars, std::span<const float> rightBars);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct ChannelState {
        std::array<float, 24> barData{};
        std::array<float, 24> peakData{};
        std::array<float, 24> displayData{};
    };

    ChannelState m_left;
    ChannelState m_right;
    bool m_stereo = false;

    static constexpr float PeakDecayRate = 2.0f;
    static constexpr float SmoothingFactor = 0.4f;
    static constexpr float MinDb = -80.0f;
    static constexpr float MaxDb = 0.0f;

    void updateChannelState(ChannelState &state, std::span<const float> barData);
    void drawChannelBars(QPainter &painter, const ChannelState &state, float baselineY, float maxBarHeight, float direction) const;
    [[nodiscard]] float dbToNormalized(float db) const;
};
