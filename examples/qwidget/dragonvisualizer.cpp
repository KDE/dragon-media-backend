/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "dragonvisualizer.h"

#include <QLinearGradient>
#include <QPaintEvent>
#include <QPainter>

#include <algorithm>
#include <span>

DragonVisualizer::DragonVisualizer(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(80);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_OpaquePaintEvent);

    for (auto *state : {&m_left, &m_right}) {
        state->barData.fill(MinDb);
        state->peakData.fill(MinDb);
        state->displayData.fill(MinDb);
    }
}

DragonVisualizer::~DragonVisualizer() = default;

void DragonVisualizer::updateBarData(std::span<const float> barData)
{
    m_stereo = false;
    updateChannelState(m_left, barData);
    update();
}

void DragonVisualizer::updateStereoBarData(std::span<const float> leftBars, std::span<const float> rightBars)
{
    m_stereo = true;
    updateChannelState(m_left, leftBars);
    updateChannelState(m_right, rightBars);
    update();
}

void DragonVisualizer::updateChannelState(ChannelState &state, std::span<const float> barData)
{
    const size_t numBars = std::min(barData.size(), state.barData.size());

    for (size_t i = 0; i < numBars; ++i) {
        const float newValue = barData[i];
        state.barData[i] = newValue;

        if (newValue > state.peakData[i]) {
            state.peakData[i] = newValue;
        } else {
            state.peakData[i] -= PeakDecayRate;
            if (state.peakData[i] < newValue) {
                state.peakData[i] = newValue;
            }
            if (state.peakData[i] < MinDb) {
                state.peakData[i] = MinDb;
            }
        }
    }

    for (size_t i = 0; i < state.barData.size(); ++i) {
        const float targetValue = state.barData[i];
        state.displayData[i] += (targetValue - state.displayData[i]) * SmoothingFactor;
    }
}

float DragonVisualizer::dbToNormalized(float db) const
{
    const float normalized = (db - MinDb) / (MaxDb - MinDb);
    return std::clamp(normalized, 0.0f, 1.0f);
}

void DragonVisualizer::drawChannelBars(QPainter &painter, const ChannelState &state, float baselineY, float maxBarHeight, float direction) const
{
    const size_t numBars = state.displayData.size();
    const int width = this->width();

    constexpr int BarSpacing = 2;
    const int totalSpacing = static_cast<int>((numBars + 1) * BarSpacing);
    const int availableWidth = width - totalSpacing;
    const float barWidthF = static_cast<float>(availableWidth) / static_cast<float>(numBars);

    QLinearGradient gradient(0, baselineY, 0, baselineY + direction * maxBarHeight);
    gradient.setColorAt(0.0, QColor(0, 200, 80));
    gradient.setColorAt(0.5, QColor(255, 220, 0));
    gradient.setColorAt(0.85, QColor(255, 100, 0));
    gradient.setColorAt(1.0, QColor(255, 50, 50));

    constexpr float PeakIndicatorHeight = 2.0f;

    for (size_t i = 0; i < numBars; ++i) {
        const float barX = static_cast<float>(BarSpacing) + static_cast<float>(i) * (barWidthF + static_cast<float>(BarSpacing));

        const float normalizedValue = dbToNormalized(state.displayData[i]);
        const float barHeight = normalizedValue * maxBarHeight;

        if (barHeight >= 1.0f) {
            const float barTop = direction < 0.0f ? (baselineY - barHeight) : baselineY;
            QRectF barRect(barX, barTop, barWidthF, barHeight);
            painter.fillRect(barRect, QBrush(gradient));

            painter.setPen(QPen(QColor(255, 255, 255, 40), 1));
            painter.drawLine(QPointF(barX, barTop + 1.0f), QPointF(barX, barTop + barHeight - 1.0f));
        }

        const float normalizedPeak = dbToNormalized(state.peakData[i]);
        if (normalizedPeak > 0.01f) {
            const float peakOffset = normalizedPeak * maxBarHeight;
            const float peakY = direction < 0.0f ? (baselineY - peakOffset) : (baselineY + peakOffset - PeakIndicatorHeight);
            painter.fillRect(QRectF(barX, peakY, barWidthF, PeakIndicatorHeight), QColor(255, 255, 255, 180));
        }
    }
}

void DragonVisualizer::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRect rect = this->rect();
    const int height = rect.height();

    painter.fillRect(rect, QColor(20, 20, 30));

    if (m_stereo) {
        const float midY = static_cast<float>(height) * 0.5f;
        const float halfSpan = std::max(0.0f, midY - 3.0f);
        drawChannelBars(painter, m_left, midY - 1.0f, halfSpan, -1.0f);
        drawChannelBars(painter, m_right, midY + 1.0f, halfSpan, 1.0f);

        painter.setPen(QPen(QColor(60, 60, 80), 1));
        painter.drawLine(QPointF(0.0f, midY), QPointF(static_cast<float>(rect.width()), midY));
    } else {
        drawChannelBars(painter, m_left, static_cast<float>(height - 2), static_cast<float>(height - 4), -1.0f);
    }

    painter.setPen(QPen(QColor(60, 60, 80), 1));
    painter.drawRect(rect.adjusted(0, 0, -1, -1));
}

void DragonVisualizer::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    update();
}
