/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "replaygaindialog.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace
{
// Slider works in 0.5 dB increments from -15.0 dB to +15.0 dB.
constexpr int SLIDER_STEPS_PER_DB = 2;
constexpr int MIN_SLIDER_VALUE = -15 * SLIDER_STEPS_PER_DB;
constexpr int MAX_SLIDER_VALUE = 15 * SLIDER_STEPS_PER_DB;
}

ReplayGainDialog::ReplayGainDialog(const ReplayGainSettings &settings, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(i18n("ReplayGain Settings"));
    setMinimumWidth(420);

    auto *mainLayout = new QVBoxLayout(this);
    auto *formLayout = new QFormLayout();

    m_modeComboBox = new QComboBox(this);
    m_modeComboBox->addItem(i18n("Off"), static_cast<int>(DragonReplayGain::Mode::Off));
    m_modeComboBox->addItem(i18n("Track"), static_cast<int>(DragonReplayGain::Mode::Track));
    m_modeComboBox->addItem(i18n("Album"), static_cast<int>(DragonReplayGain::Mode::Album));
    formLayout->addRow(i18n("Mode:"), m_modeComboBox);

    auto *preampRow = new QHBoxLayout();
    m_preampSlider = new QSlider(Qt::Horizontal, this);
    m_preampSlider->setRange(MIN_SLIDER_VALUE, MAX_SLIDER_VALUE);
    m_preampSlider->setSingleStep(1);
    m_preampSlider->setPageStep(2);
    m_preampSlider->setTickPosition(QSlider::TicksBelow);
    m_preampSlider->setTickInterval(5 * SLIDER_STEPS_PER_DB);
    m_preampValueLabel = new QLabel(this);
    m_preampValueLabel->setMinimumWidth(64);
    m_preampValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    preampRow->addWidget(m_preampSlider, 1);
    preampRow->addWidget(m_preampValueLabel);
    formLayout->addRow(i18n("Pre-amp (with ReplayGain info):"), preampRow);

    auto *fallbackRow = new QHBoxLayout();
    m_fallbackSlider = new QSlider(Qt::Horizontal, this);
    m_fallbackSlider->setRange(MIN_SLIDER_VALUE, MAX_SLIDER_VALUE);
    m_fallbackSlider->setSingleStep(1);
    m_fallbackSlider->setPageStep(2);
    m_fallbackSlider->setTickPosition(QSlider::TicksBelow);
    m_fallbackSlider->setTickInterval(5 * SLIDER_STEPS_PER_DB);
    m_fallbackValueLabel = new QLabel(this);
    m_fallbackValueLabel->setMinimumWidth(64);
    m_fallbackValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    fallbackRow->addWidget(m_fallbackSlider, 1);
    fallbackRow->addWidget(m_fallbackValueLabel);
    formLayout->addRow(i18n("Fallback pre-amp (without ReplayGain info):"), fallbackRow);

    m_preventClippingCheckBox = new QCheckBox(i18n("Prevent clipping"), this);
    m_preventClippingCheckBox->setToolTip(i18n("Cap applied gain using peak metadata so output does not exceed 0 dBFS"));
    formLayout->addRow(QString{}, m_preventClippingCheckBox);

    mainLayout->addLayout(formLayout);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, this);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttonBox->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this]() {
        applySettingsToUi(ReplayGainSettings{});
        emitSettingsChanged();
    });
    mainLayout->addWidget(buttonBox);

    applySettingsToUi(settings);

    connect(m_modeComboBox, &QComboBox::currentIndexChanged, this, [this]() {
        emitSettingsChanged();
    });
    connect(m_preampSlider, &QSlider::valueChanged, this, [this](int value) {
        m_preampValueLabel->setText(formatDb(sliderToDb(value)));
        emitSettingsChanged();
    });
    connect(m_fallbackSlider, &QSlider::valueChanged, this, [this](int value) {
        m_fallbackValueLabel->setText(formatDb(sliderToDb(value)));
        emitSettingsChanged();
    });
    connect(m_preventClippingCheckBox, &QCheckBox::toggled, this, [this]() {
        emitSettingsChanged();
    });
}

ReplayGainSettings ReplayGainDialog::settings() const
{
    ReplayGainSettings result;
    result.mode = static_cast<DragonReplayGain::Mode>(m_modeComboBox->currentData().toInt());
    result.preampDb = sliderToDb(m_preampSlider->value());
    result.fallbackGainDb = sliderToDb(m_fallbackSlider->value());
    result.preventClipping = m_preventClippingCheckBox->isChecked();
    return result;
}

void ReplayGainDialog::applySettingsToUi(const ReplayGainSettings &settings)
{
    const QSignalBlocker modeBlocker(m_modeComboBox);
    const QSignalBlocker preampBlocker(m_preampSlider);
    const QSignalBlocker fallbackBlocker(m_fallbackSlider);
    const QSignalBlocker clippingBlocker(m_preventClippingCheckBox);

    const int modeIndex = m_modeComboBox->findData(static_cast<int>(settings.mode));
    if (modeIndex >= 0) {
        m_modeComboBox->setCurrentIndex(modeIndex);
    }

    const int preampVal = dbToSlider(settings.preampDb);
    m_preampSlider->setValue(preampVal);
    m_preampValueLabel->setText(formatDb(sliderToDb(preampVal)));

    const int fallbackVal = dbToSlider(settings.fallbackGainDb);
    m_fallbackSlider->setValue(fallbackVal);
    m_fallbackValueLabel->setText(formatDb(sliderToDb(fallbackVal)));

    m_preventClippingCheckBox->setChecked(settings.preventClipping);
}

void ReplayGainDialog::emitSettingsChanged()
{
    Q_EMIT settingsChanged(settings());
}

QString ReplayGainDialog::formatDb(double db)
{
    const QString sign = db > 0.0 ? u"+"_s : QString{};
    return i18n("%1%2 dB", sign, QString::number(db, 'f', 1));
}

int ReplayGainDialog::dbToSlider(double db)
{
    const int raw = static_cast<int>(std::lround(db * SLIDER_STEPS_PER_DB));
    return std::clamp(raw, MIN_SLIDER_VALUE, MAX_SLIDER_VALUE);
}

double ReplayGainDialog::sliderToDb(int value)
{
    return static_cast<double>(value) / SLIDER_STEPS_PER_DB;
}
