// SPDX-License-Identifier: MIT
// Compact waveforms: computed in the background (newest request first), kept in memory and in
// ~/.cache/chameleon-sounds/waveforms, drawn by the Waveform item.
#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QQuickPaintedItem>
#include <QSet>
#include <QThreadPool>

class WaveformCache : public QObject
{
    Q_OBJECT
public:
    static WaveformCache *instance();
    // The peaks if known; otherwise empty, and ready(path) follows once they are
    QByteArray peaks(const QString &path);

Q_SIGNALS:
    void ready(const QString &path);

private:
    WaveformCache();
    QString cacheFile(const QString &path) const;
    QHash<QString, QByteArray> m_memory;
    QList<QString> m_order;         // for forgetting the oldest when there are too many
    QSet<QString> m_pending;
    QSet<QString> m_failed;
    QThreadPool m_pool;
    int m_priority = 0;
    QString m_dir;
};

class WaveformItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)     // -1: not playing
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor playedColor READ playedColor WRITE setPlayedColor NOTIFY colorChanged)
    // When set, bars fade from color (left) to endColor (right); played ones from playedColor to playedEndColor
    Q_PROPERTY(QColor endColor MEMBER m_endColor NOTIFY colorChanged)
    Q_PROPERTY(QColor playedEndColor MEMBER m_playedEndColor NOTIFY colorChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)

public:
    explicit WaveformItem(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

    QString source() const { return m_source; }
    void setSource(const QString &source);
    qreal progress() const { return m_progress; }
    void setProgress(qreal progress);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor playedColor() const { return m_playedColor; }
    void setPlayedColor(const QColor &color);
    bool loaded() const { return !m_peaks.isEmpty(); }

Q_SIGNALS:
    void sourceChanged();
    void progressChanged();
    void colorChanged();
    void loadedChanged();

private:
    void load();
    QString m_source;
    QByteArray m_peaks;
    qreal m_progress = -1;
    QColor m_color = QColor(128, 128, 128);
    QColor m_playedColor = QColor(61, 174, 233);
    QColor m_endColor;
    QColor m_playedEndColor;
};
