/*
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "player/dragonplayer_p.h"
#include "player/pipe.h"
#include <dragonplayer.h>
#include <dragonspectrumanalyzer.h>

#include "dragonmediabackend_fft_logging.h"
#include "fft/fftpipeline.h"
#include "fft/pcmblock.h"

#include <QMetaObject>
#include <QPointer>

#include <atomic>
#include <cstdint>

class DragonSpectrumAnalyzerPrivate
{
public:
    QPointer<DragonPlayer> player;
    QMetaObject::Connection trackChangedConnection;
    QMetaObject::Connection playbackStateChangedConnection;
    QMetaObject::Connection playerDestroyedConnection;

    Pipe<PcmBlock> fftPipe{256};
    FftPipeline fftPipeline{&fftPipe};
    std::atomic<std::uint64_t> frameGeneration{0};
    DragonSpectrumAnalyzer::Mode currentMode = DragonSpectrumAnalyzer::Mode::Off;
    DragonSpectrumAnalyzer::ChannelMode currentChannelMode = DragonSpectrumAnalyzer::ChannelMode::Mono;
    int currentRate = 60;
    bool lastActive = false;

    void disconnectPlayer()
    {
        QObject::disconnect(trackChangedConnection);
        QObject::disconnect(playbackStateChangedConnection);
        QObject::disconnect(playerDestroyedConnection);
    }

    void attachTap()
    {
        auto *priv = player ? player->d.get() : nullptr;
        if (priv && priv->playbackPipeline()) {
            auto *pipeline = priv->playbackPipeline();
            if (pipeline->fftPipe() && pipeline->fftPipe() != &fftPipe) {
                qCWarning(dragonMediaBackendFft) << "Replacing an active DragonSpectrumAnalyzer tap on DragonPlayer; only one analyzer per player is supported";
            }
            pipeline->setFftPipe(&fftPipe);
        }
    }

    void detachTap()
    {
        auto *priv = player ? player->d.get() : nullptr;
        if (priv && priv->playbackPipeline()) {
            priv->playbackPipeline()->clearFftPipe(&fftPipe);
        }
    }

    void activate(DragonSpectrumAnalyzer *q)
    {
        attachTap();
        fftPipeline.setMode(currentMode);
        fftPipeline.setChannelMode(currentChannelMode);
        if (q->isActive()) {
            fftPipeline.restart();
        }
    }

    void deactivate()
    {
        detachTap();
        fftPipeline.stop();
        fftPipe.consumer().drain();
        frameGeneration.fetch_add(1, std::memory_order_relaxed);
    }

    void syncActive(DragonSpectrumAnalyzer *q)
    {
        const bool nowActive = q->isActive();
        if (lastActive != nowActive) {
            lastActive = nowActive;
            Q_EMIT q->activeChanged(nowActive);
        }
    }
};

DragonSpectrumAnalyzer::DragonSpectrumAnalyzer(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<DragonSpectrumAnalyzerPrivate>())
{
    d->fftPipeline.setFrameCallback([this](DragonFftFrame frame) {
        const auto gen = d->frameGeneration.load(std::memory_order_relaxed);
        QMetaObject::invokeMethod(
            this,
            [this, gen, f = std::move(frame)]() mutable {
                if (d->frameGeneration.load(std::memory_order_relaxed) != gen) {
                    return;
                }
                Q_EMIT frameReady(f);
            },
            Qt::QueuedConnection);
    });
}

DragonSpectrumAnalyzer::DragonSpectrumAnalyzer(DragonPlayer *player, QObject *parent)
    : DragonSpectrumAnalyzer(parent)
{
    setPlayer(player);
}

DragonSpectrumAnalyzer::~DragonSpectrumAnalyzer()
{
    d->disconnectPlayer();
    d->deactivate();
}

DragonPlayer *DragonSpectrumAnalyzer::player() const
{
    return d->player;
}

void DragonSpectrumAnalyzer::setPlayer(DragonPlayer *player)
{
    if (d->player == player) {
        return;
    }

    d->disconnectPlayer();
    if (d->player) {
        d->deactivate();
    }

    d->player = player;

    if (d->player) {
        d->trackChangedConnection = connect(d->player, &DragonPlayer::trackChanged, this, [this]() {
            if (isActive()) {
                d->fftPipeline.restart();
            }
        });

        d->playbackStateChangedConnection =
            connect(d->player, &DragonPlayer::playbackStateChanged, this, [this](DragonPlayer::PlaybackState newState, DragonPlayer::PlaybackState) {
                if (d->currentMode == DragonSpectrumAnalyzer::Mode::Off) {
                    return;
                }
                if (newState == DragonPlayer::PlaybackState::StoppedState || newState == DragonPlayer::PlaybackState::PausedState) {
                    d->fftPipeline.stop();
                    d->syncActive(this);
                } else if (newState == DragonPlayer::PlaybackState::PlayingState) {
                    d->attachTap();
                    d->fftPipeline.restart();
                    d->syncActive(this);
                }
            });

        d->playerDestroyedConnection = connect(d->player, &QObject::destroyed, this, [this]() {
            d->disconnectPlayer();
            d->fftPipeline.stop();
            d->fftPipe.consumer().drain();
            d->frameGeneration.fetch_add(1, std::memory_order_relaxed);
            d->player = nullptr;
            const QPointer<DragonSpectrumAnalyzer> self(this);
            Q_EMIT playerChanged(nullptr);
            if (!self) {
                return;
            }
            d->syncActive(this);
        });

        if (d->currentMode != DragonSpectrumAnalyzer::Mode::Off) {
            d->activate(this);
        }
    }

    const QPointer<DragonSpectrumAnalyzer> self(this);
    Q_EMIT playerChanged(d->player);
    if (!self) {
        return;
    }
    d->syncActive(this);
}

DragonSpectrumAnalyzer::Mode DragonSpectrumAnalyzer::mode() const
{
    return d->currentMode;
}

DragonSpectrumAnalyzer::ChannelMode DragonSpectrumAnalyzer::channelMode() const
{
    return d->currentChannelMode;
}

int DragonSpectrumAnalyzer::frameRate() const
{
    return d->currentRate;
}

bool DragonSpectrumAnalyzer::isActive() const
{
    return d->currentMode != DragonSpectrumAnalyzer::Mode::Off && d->player && d->player->playbackState() == DragonPlayer::PlaybackState::PlayingState;
}

void DragonSpectrumAnalyzer::setMode(Mode mode)
{
    if (d->currentMode == mode) {
        return;
    }

    const bool wasOff = d->currentMode == DragonSpectrumAnalyzer::Mode::Off;
    d->currentMode = mode;
    d->fftPipeline.setMode(mode);

    if (mode != DragonSpectrumAnalyzer::Mode::Off) {
        if (d->player && wasOff) {
            d->activate(this);
        }
    } else {
        d->deactivate();
    }

    const QPointer<DragonSpectrumAnalyzer> self(this);
    Q_EMIT modeChanged(mode);
    if (!self) {
        return;
    }
    d->syncActive(this);
}

void DragonSpectrumAnalyzer::setChannelMode(ChannelMode channelMode)
{
    if (d->currentChannelMode == channelMode) {
        return;
    }

    d->currentChannelMode = channelMode;
    d->fftPipeline.setChannelMode(channelMode);
    Q_EMIT channelModeChanged(channelMode);
}

void DragonSpectrumAnalyzer::setFrameRate(int framesPerSecond)
{
    if (framesPerSecond <= 0) {
        framesPerSecond = 1;
    }
    if (d->currentRate == framesPerSecond) {
        return;
    }
    d->currentRate = framesPerSecond;
    d->fftPipeline.setFftRate(framesPerSecond);

    Q_EMIT frameRateChanged(framesPerSecond);
}

std::size_t DragonSpectrumAnalyzer::fftPipeReady() const
{
    return d->fftPipe.consumer().ready();
}
