// SPDX-License-Identifier: MIT
#include "mpris.h"
#include "player.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>

namespace {
const QString OBJECT_PATH = QStringLiteral("/org/mpris/MediaPlayer2");
}

MprisRoot::MprisRoot(QObject *parent, Player *player)
    : QDBusAbstractAdaptor(parent)
    , m_player(player)
{
}

QStringList MprisRoot::supportedMimeTypes() const
{
    return {QStringLiteral("audio/x-wav"), QStringLiteral("audio/wav"), QStringLiteral("audio/flac"),
            QStringLiteral("audio/mpeg"), QStringLiteral("audio/ogg"), QStringLiteral("audio/x-aiff"),
            QStringLiteral("audio/mp4")};
}

void MprisRoot::Raise()
{
    Q_EMIT m_player->raiseRequested();
}

void MprisRoot::Quit()
{
    QCoreApplication::quit();
}

MprisPlayer::MprisPlayer(QObject *parent, Player *player)
    : QDBusAbstractAdaptor(parent)
    , m_player(player)
{
    connect(player, &Player::playingChanged, this, [this] {
        changed({{QStringLiteral("PlaybackStatus"), playbackStatus()}});
    });
    connect(player, &Player::sourceChanged, this, [this] {
        changed({{QStringLiteral("Metadata"), metadata()}, {QStringLiteral("CanPlay"), canPlay()},
                 {QStringLiteral("CanPause"), canPlay()}, {QStringLiteral("CanSeek"), canPlay()}});
    });
    connect(player, &Player::durationChanged, this, [this] {
        changed({{QStringLiteral("Metadata"), metadata()}});
    });
    connect(player, &Player::volumeChanged, this, [this] {
        changed({{QStringLiteral("Volume"), volume()}});
    });
    connect(player, &Player::loopChanged, this, [this] {
        changed({{QStringLiteral("LoopStatus"), loopStatus()}});
    });
    connect(player, &Player::seeked, this, [this](qint64 ms) {
        Q_EMIT Seeked(ms * 1000);
    });
}

void MprisPlayer::changed(const QVariantMap &properties)
{
    QDBusMessage signal = QDBusMessage::createSignal(OBJECT_PATH, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                     QStringLiteral("PropertiesChanged"));
    signal << QStringLiteral("org.mpris.MediaPlayer2.Player") << properties << QStringList();
    QDBusConnection::sessionBus().send(signal);
}

QString MprisPlayer::playbackStatus() const
{
    if (m_player->playing()) {
        return QStringLiteral("Playing");
    }
    return m_player->source().isEmpty() || m_player->position() == 0 ? QStringLiteral("Stopped") : QStringLiteral("Paused");
}

QString MprisPlayer::loopStatus() const
{
    return m_player->loop() ? QStringLiteral("Track") : QStringLiteral("None");
}

void MprisPlayer::setLoopStatus(const QString &status)
{
    m_player->setLoop(status != QLatin1String("None"));
}

QDBusObjectPath MprisPlayer::trackId() const
{
    // A valid object path per sound
    const QByteArray hash = QCryptographicHash::hash(m_player->source().toUtf8(), QCryptographicHash::Md5).toHex();
    return QDBusObjectPath(QStringLiteral("/tech/gumshoe/sounds/track/") + QString::fromLatin1(hash));
}

QVariantMap MprisPlayer::metadata() const
{
    if (m_player->source().isEmpty()) {
        return {{QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack")))}};
    }
    QVariantMap map = {
        {QStringLiteral("mpris:trackid"), QVariant::fromValue(trackId())},
        {QStringLiteral("xesam:title"), m_player->title()},
        {QStringLiteral("xesam:url"), QUrl::fromLocalFile(m_player->source()).toString()},
        {QStringLiteral("mpris:length"), qlonglong(m_player->duration() * 1000)},
    };
    if (!m_player->collection().isEmpty()) {
        map.insert(QStringLiteral("xesam:album"), m_player->collection());
        map.insert(QStringLiteral("xesam:artist"), QStringList{m_player->collection()});
    }
    return map;
}

double MprisPlayer::volume() const
{
    return m_player->volume();
}

void MprisPlayer::setVolume(double volume)
{
    m_player->setVolume(volume);
}

qlonglong MprisPlayer::position() const
{
    return m_player->position() * 1000;
}

bool MprisPlayer::canPlay() const
{
    return !m_player->source().isEmpty();
}

void MprisPlayer::Next() { Q_EMIT m_player->nextRequested(); }
void MprisPlayer::Previous() { Q_EMIT m_player->previousRequested(); }
void MprisPlayer::Pause() { m_player->pause(); }
void MprisPlayer::PlayPause() { m_player->toggle(); }
void MprisPlayer::Stop() { m_player->stop(); }
void MprisPlayer::Play() { m_player->resume(); }

void MprisPlayer::Seek(qlonglong offset)
{
    m_player->seek(m_player->position() + offset / 1000);
}

void MprisPlayer::SetPosition(const QDBusObjectPath &track, qlonglong position)
{
    if (track == trackId()) {
        m_player->seek(position / 1000);
    }
}

void MprisPlayer::OpenUri(const QString &uri)
{
    const QUrl url(uri);
    if (url.isLocalFile()) {
        m_player->play(url.toLocalFile());
    }
}

bool startMpris(Player *player)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }
    auto *object = new QObject(player);
    new MprisRoot(object, player);
    new MprisPlayer(object, player);
    // A second copy gets its own name, so both show up in the panel instead of the second failing
    QString service = QStringLiteral("org.mpris.MediaPlayer2.chameleon-sounds");
    if (!bus.registerService(service)) {
        service += QStringLiteral(".instance%1").arg(QCoreApplication::applicationPid());
        bus.registerService(service);
    }
    return bus.registerObject(OBJECT_PATH, object);
}
