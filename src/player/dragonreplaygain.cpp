/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "dragonreplaygain.h"
#include "dragonplayer.h"
#include "voice/replaygain.h"

#include <cmath>
#include <mutex>

class DragonReplayGainPrivate
{
public:
    mutable std::mutex mutex;
    ReplayGain::Settings settings;
};

DragonReplayGain::DragonReplayGain(DragonPlayer *parent)
    : QObject(parent)
    , d(std::make_unique<DragonReplayGainPrivate>())
{
}

DragonReplayGain::~DragonReplayGain() = default;

DragonReplayGain::Mode DragonReplayGain::mode() const
{
    std::scoped_lock lock(d->mutex);
    return d->settings.mode;
}

double DragonReplayGain::preampDb() const
{
    std::scoped_lock lock(d->mutex);
    return d->settings.preampDb;
}

double DragonReplayGain::fallbackGainDb() const
{
    std::scoped_lock lock(d->mutex);
    return d->settings.fallbackGainDb;
}

bool DragonReplayGain::preventClipping() const
{
    std::scoped_lock lock(d->mutex);
    return d->settings.preventClipping;
}

void DragonReplayGain::setMode(Mode mode)
{
    {
        std::scoped_lock lock(d->mutex);
        if (d->settings.mode == mode) {
            return;
        }
        d->settings.mode = mode;
    }
    Q_EMIT modeChanged(mode);
}

void DragonReplayGain::setPreampDb(double preampDb)
{
    const double sanitized = std::isfinite(preampDb) ? preampDb : 0.0;
    {
        std::scoped_lock lock(d->mutex);
        if (d->settings.preampDb == sanitized) {
            return;
        }
        d->settings.preampDb = sanitized;
    }
    Q_EMIT preampDbChanged(sanitized);
}

void DragonReplayGain::setFallbackGainDb(double fallbackGainDb)
{
    const double sanitized = std::isfinite(fallbackGainDb) ? fallbackGainDb : 0.0;
    {
        std::scoped_lock lock(d->mutex);
        if (d->settings.fallbackGainDb == sanitized) {
            return;
        }
        d->settings.fallbackGainDb = sanitized;
    }
    Q_EMIT fallbackGainDbChanged(sanitized);
}

void DragonReplayGain::setPreventClipping(bool prevent)
{
    {
        std::scoped_lock lock(d->mutex);
        if (d->settings.preventClipping == prevent) {
            return;
        }
        d->settings.preventClipping = prevent;
    }
    Q_EMIT preventClippingChanged(prevent);
}

ReplayGain::Settings DragonReplayGain::snapshot() const
{
    std::scoped_lock lock(d->mutex);
    return d->settings;
}
