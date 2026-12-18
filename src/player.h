// SPDX-License-Identifier: MIT
// Plays one sound at a time; the window, the panel's media controls (MPRIS) and media keys drive it.
#pragma once

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QObject>

class Player : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString source READ source NOTIFY sourceChanged)
    Q_PROPERTY(QString title READ title NOTIFY sourceChanged)
    Q_PROPERTY(QString collection READ collection NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY positionChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool loop READ loop WRITE setLoop NOTIFY loopChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit Player(QObject *parent = nullptr);

    QString source() const { return m_source; }
    QString title() const { return m_title; }
    QString collection() const { return m_collection; }
    bool playing() const;
    qint64 position() const { return m_player.position(); }
    qint64 duration() const;
    qreal progress() const;
    qreal volume() const { return m_output.volume(); }
    void setVolume(qreal volume);
    bool loop() const { return m_loop; }
    void setLoop(bool loop);
    QString error() const { return m_error; }

    // Plays a sound from the start (title and collection are what the panel shows)
    Q_INVOKABLE void play(const QString &path, const QString &title = QString(), const QString &collection = QString(),
                          qint64 knownDuration = 0);
    // Loads a sound without playing it
    Q_INVOKABLE void cue(const QString &path, const QString &title = QString(), const QString &collection = QString());
    Q_INVOKABLE void resume();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 ms);
    Q_INVOKABLE void seekFraction(qreal fraction);

Q_SIGNALS:
    void sourceChanged();
    void playingChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void loopChanged();
    void errorChanged();
    void seeked(qint64 ms);
    // From the panel or media keys: the window moves to the next or previous sound in the list
    void nextRequested();
    void previousRequested();
    void raiseRequested();

private:
    QMediaPlayer m_player;
    QAudioOutput m_output;
    QString m_source, m_title, m_collection, m_error;
    qint64 m_knownDuration = 0;
    bool m_loop = false;
};
