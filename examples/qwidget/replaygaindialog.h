/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#pragma once

#include <DragonReplayGain>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QSlider;

struct ReplayGainSettings {
    DragonReplayGain::Mode mode = DragonReplayGain::Mode::Off;
    double preampDb = 0.0;
    double fallbackGainDb = 0.0;
    bool preventClipping = true;

    [[nodiscard]] bool operator==(const ReplayGainSettings &other) const = default;
};

class ReplayGainDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ReplayGainDialog(const ReplayGainSettings &settings, QWidget *parent = nullptr);

    [[nodiscard]] ReplayGainSettings settings() const;

Q_SIGNALS:
    void settingsChanged(const ReplayGainSettings &settings);

private:
    void applySettingsToUi(const ReplayGainSettings &settings);
    void emitSettingsChanged();
    [[nodiscard]] static QString formatDb(double db);
    [[nodiscard]] static int dbToSlider(double db);
    [[nodiscard]] static double sliderToDb(int value);

    QComboBox *m_modeComboBox = nullptr;
    QSlider *m_preampSlider = nullptr;
    QLabel *m_preampValueLabel = nullptr;
    QSlider *m_fallbackSlider = nullptr;
    QLabel *m_fallbackValueLabel = nullptr;
    QCheckBox *m_preventClippingCheckBox = nullptr;
};
