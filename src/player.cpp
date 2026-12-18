// SPDX-License-Identifier: MIT
#include "player.h"

#include <QFileInfo>
#include <QSettings>
#include <QUrl>

Player::Player(QObject *parent)
    : QObject(parent)
{
    m_player.setAudioOutput(&m_output);
    m_output.setVolume(QSettings().value(QStringLiteral("player/volume"), 0.8).toReal());
    connect(&m_player, &QMediaPlayer::playbackStateChanged, this, &Player::playingChanged);
    connect(&m_player, &QMediaPlayer::positionChanged, this, &Player::positionChanged);
    connect(&m_player, &QMediaPlayer::durationChanged, this, &Player::durationChanged);
    connect(&m_output, &QAudioOutput::volumeChanged, this, &Player::volumeChanged);
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &text) {
        m_error = text;
        Q_EMIT errorChanged();
    });
}

bool Player::playing() const
{
    return m_player.playbackState() == QMediaPlayer::PlayingState;
}

qint64 Player::duration() const
{
    return m_player.duration() > 0 ? m_player.duration() : m_knownDuration;
}

qreal Player::progress() const
{
    const qint64 d = duration();
    return d > 0 ? qBound<qreal>(0, qreal(m_player.position()) / d, 1) : 0;
}

void Player::setVolume(qreal volume)
{
    m_output.setVolume(qBound<qreal>(0, volume, 1));
    QSettings().setValue(QStringLiteral("player/volume"), m_output.volume());
}

void Player::setLoop(bool loop)
{
    if (loop != m_loop) {
        m_loop = loop;
        m_player.setLoops(loop ? QMediaPlayer::Infinite : QMediaPlayer::Once);
        Q_EMIT loopChanged();
    }
}

void Player::play(const QString &path, const QString &title, const QString &collection, qint64 knownDuration)
{
    if (!m_error.isEmpty()) {
        m_error.clear();
        Q_EMIT errorChanged();
    }
    if (path != m_source) {
        m_source = path;
        m_title = title.isEmpty() ? QFileInfo(path).completeBaseName() : title;
        m_collection = collection;
        m_knownDuration = knownDuration;
        m_player.setSource(QUrl::fromLocalFile(path));
        Q_EMIT sourceChanged();
        Q_EMIT durationChanged();
    } else {
        m_player.setPosition(0);
    }
    m_player.play();
}

void Player::cue(const QString &path, const QString &title, const QString &collection)
{
    m_source = path;
    m_title = title.isEmpty() ? QFileInfo(path).completeBaseName() : title;
    m_collection = collection;
    m_player.setSource(QUrl::fromLocalFile(path));
    Q_EMIT sourceChanged();
    Q_EMIT durationChanged();
}

void Player::resume()
{
    if (!m_source.isEmpty()) {
        m_player.play();
    }
}

void Player::pause()
{
    m_player.pause();
}

void Player::toggle()
{
    playing() ? pause() : resume();
}

void Player::stop()
{
    m_player.stop();
}

void Player::seek(qint64 ms)
{
    m_player.setPosition(qBound<qint64>(0, ms, qMax<qint64>(0, duration())));
    Q_EMIT seeked(m_player.position());
}

void Player::seekFraction(qreal fraction)
{
    seek(qint64(qBound<qreal>(0, fraction, 1) * duration()));
    if (!playing()) {
        resume();
    }
}
