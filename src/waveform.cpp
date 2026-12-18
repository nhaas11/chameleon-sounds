// SPDX-License-Identifier: MIT
#include "waveform.h"
#include "peaks.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>

#include <cmath>

namespace {
constexpr int MEMORY_LIMIT = 4000;      // waveforms kept in memory (600 bytes each)
}

WaveformCache *WaveformCache::instance()
{
    static WaveformCache *cache = new WaveformCache;
    return cache;
}

WaveformCache::WaveformCache()
{
    m_dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/chameleon-sounds/waveforms");
    QDir().mkpath(m_dir);
    // Two at a time: enough to keep up with scrolling without making the drive (or a NAS) crawl
    m_pool.setMaxThreadCount(2);
}

QString WaveformCache::cacheFile(const QString &path) const
{
    // A changed file (other size or date) gets a new waveform
    const QFileInfo info(path);
    const QByteArray key = path.toUtf8() + '|' + QByteArray::number(info.size()) + '|'
        + QByteArray::number(info.lastModified().toSecsSinceEpoch());
    return m_dir + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex())
        + QStringLiteral(".peaks");
}

QByteArray WaveformCache::peaks(const QString &path)
{
    if (path.isEmpty()) {
        return {};
    }
    const auto known = m_memory.constFind(path);
    if (known != m_memory.cend()) {
        return known.value();
    }
    if (m_pending.contains(path) || m_failed.contains(path)) {
        return {};
    }
    const QString file = cacheFile(path);
    QFile cached(file);
    if (cached.open(QIODevice::ReadOnly)) {
        const QByteArray data = cached.readAll();
        if (data.size() == PEAK_COUNT) {
            m_memory.insert(path, data);
            m_order << path;
            return data;
        }
    }
    m_pending.insert(path);
    // The newest request first: the rows on screen now, not the ones scrolled past
    m_pool.start([this, path, file] {
        const QByteArray result = computePeaks(path);
        if (!result.isEmpty()) {
            QSaveFile save(file);
            if (save.open(QIODevice::WriteOnly)) {
                save.write(result);
                save.commit();
            }
        }
        QMetaObject::invokeMethod(this, [this, path, result] {
            m_pending.remove(path);
            if (result.isEmpty()) {
                m_failed.insert(path);
                return;
            }
            m_memory.insert(path, result);
            m_order << path;
            while (m_order.size() > MEMORY_LIMIT) {
                m_memory.remove(m_order.takeFirst());
            }
            Q_EMIT ready(path);
        }, Qt::QueuedConnection);
    }, ++m_priority);
    return {};
}

WaveformItem::WaveformItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &WaveformItem::colorChanged, this, [this] { update(); });
    connect(WaveformCache::instance(), &WaveformCache::ready, this, [this](const QString &path) {
        if (path == m_source) {
            load();
        }
    });
}

void WaveformItem::setSource(const QString &source)
{
    if (source == m_source) {
        return;
    }
    m_source = source;
    m_peaks.clear();
    load();
    Q_EMIT sourceChanged();
}

void WaveformItem::load()
{
    const bool was = loaded();
    m_peaks = WaveformCache::instance()->peaks(m_source);
    if (was != loaded()) {
        Q_EMIT loadedChanged();
    }
    update();
}

void WaveformItem::setProgress(qreal progress)
{
    if (!qFuzzyCompare(progress + 2, m_progress + 2)) {
        m_progress = progress;
        Q_EMIT progressChanged();
        update();
    }
}

void WaveformItem::setColor(const QColor &color)
{
    if (color != m_color) {
        m_color = color;
        Q_EMIT colorChanged();
        update();
    }
}

void WaveformItem::setPlayedColor(const QColor &color)
{
    if (color != m_playedColor) {
        m_playedColor = color;
        Q_EMIT colorChanged();
        update();
    }
}

void WaveformItem::paint(QPainter *painter)
{
    const qreal w = width();
    const qreal h = height();
    const qreal middle = h / 2;
    if (w < 2 || h < 2) {
        return;
    }
    if (m_peaks.isEmpty()) {
        QColor faint = m_color;
        faint.setAlphaF(faint.alphaF() * 0.35);
        painter->fillRect(QRectF(0, middle - 0.5, w, 1), faint);
        return;
    }
    // Bars two pixels wide with a one-pixel gap, mirrored around the middle line
    const qreal barWidth = 2;
    const qreal step = 3;
    const int bars = qMax(1, int(w / step));
    const qreal playedX = m_progress >= 0 ? m_progress * w : -1;
    for (int b = 0; b < bars; ++b) {
        const int from = b * PEAK_COUNT / bars;
        const int to = qMax(from + 1, (b + 1) * PEAK_COUNT / bars);
        int peak = 0;
        for (int i = from; i < to && i < PEAK_COUNT; ++i) {
            peak = qMax(peak, int(quint8(m_peaks[i])));
        }
        const qreal barHeight = qMax<qreal>(1, peak / 255.0 * (h - 2));
        const qreal x = b * step;
        const bool played = x + barWidth / 2 <= playedX;
        const QColor &start = played ? m_playedColor : m_color;
        const QColor &end = played ? m_playedEndColor : m_endColor;
        QColor colour = start;
        if (end.isValid()) {
            const qreal t = bars > 1 ? qreal(b) / (bars - 1) : 0;
            colour = QColor::fromRgbF(start.redF() + (end.redF() - start.redF()) * t, start.greenF() + (end.greenF() - start.greenF()) * t,
                                      start.blueF() + (end.blueF() - start.blueF()) * t, start.alphaF() + (end.alphaF() - start.alphaF()) * t);
        }
        painter->fillRect(QRectF(x, middle - barHeight / 2, barWidth, barHeight), colour);
    }
    if (playedX >= 0) {
        painter->fillRect(QRectF(qBound<qreal>(0, playedX - 1, w - 2), 0, 2, h), m_playedEndColor.isValid() ? m_playedEndColor : m_playedColor);
    }
}
