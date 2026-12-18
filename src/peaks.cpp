// SPDX-License-Identifier: MIT
#include "peaks.h"

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QUrl>
#include <QtEndian>

#include <cmath>

namespace {

struct WavFormat {
    int formatTag = 0;      // 1 = PCM, 3 = float
    int channels = 0;
    int bits = 0;
    int blockAlign = 0;
    qint64 dataStart = 0;
    qint64 dataSize = 0;
};

bool readWavFormat(QFile &file, WavFormat &format)
{
    const QByteArray header = file.read(12);
    if (header.size() < 12 || !header.startsWith("RIFF") || header.mid(8, 4) != "WAVE") {
        return false;
    }
    while (true) {
        const QByteArray head = file.read(8);
        if (head.size() < 8) {
            return false;
        }
        const QByteArray id = head.left(4);
        const quint32 size = qFromLittleEndian<quint32>(head.constData() + 4);
        if (id == "fmt " && size >= 16) {
            const QByteArray fmt = file.read(size);
            if (fmt.size() < 16) {
                return false;
            }
            format.formatTag = qFromLittleEndian<quint16>(fmt.constData());
            format.channels = qFromLittleEndian<quint16>(fmt.constData() + 2);
            format.blockAlign = qFromLittleEndian<quint16>(fmt.constData() + 12);
            format.bits = qFromLittleEndian<quint16>(fmt.constData() + 14);
            if (format.formatTag == 0xFFFE && fmt.size() >= 26) {     // WAVE_FORMAT_EXTENSIBLE: the real type is in the GUID
                format.formatTag = qFromLittleEndian<quint16>(fmt.constData() + 24);
            }
            if (size & 1) {
                file.read(1);
            }
            continue;
        }
        if (id == "data") {
            format.dataStart = file.pos();
            format.dataSize = qMin<qint64>(size, file.size() - file.pos());
            return format.channels > 0 && format.blockAlign > 0;
        }
        if (!file.seek(file.pos() + size + (size & 1))) {
            return false;
        }
    }
}

// One sample as -1..1
float sampleAt(const char *p, const WavFormat &f)
{
    if (f.formatTag == 3) {
        if (f.bits == 32) {
            float v;
            memcpy(&v, p, 4);
            return v;
        }
        if (f.bits == 64) {
            double v;
            memcpy(&v, p, 8);
            return float(v);
        }
        return 0;
    }
    switch (f.bits) {
    case 8:
        return (quint8(*p) - 128) / 128.0f;
    case 16:
        return qFromLittleEndian<qint16>(p) / 32768.0f;
    case 24: {
        qint32 v = quint8(p[0]) | (quint8(p[1]) << 8) | (qint8(p[2]) << 16);
        return v / 8388608.0f;
    }
    case 32:
        return qFromLittleEndian<qint32>(p) / 2147483648.0f;
    default:
        return 0;
    }
}

} // namespace

QByteArray normalisePeaks(const QList<float> &values)
{
    float loudest = 0;
    for (float v : values) {
        loudest = qMax(loudest, v);
    }
    QByteArray peaks(PEAK_COUNT, '\0');
    if (values.isEmpty()) {
        return peaks;
    }
    for (int i = 0; i < PEAK_COUNT; ++i) {
        // map PEAK_COUNT buckets onto however many values there are, taking the loudest in each
        const int from = int(qint64(i) * values.size() / PEAK_COUNT);
        const int to = qMax(from + 1, int(qint64(i + 1) * values.size() / PEAK_COUNT));
        float v = 0;
        for (int j = from; j < to && j < values.size(); ++j) {
            v = qMax(v, values[j]);
        }
        const float scaled = loudest > 0.0001f ? std::sqrt(v / loudest) : 0;
        peaks[i] = char(qBound(0, int(std::lround(scaled * 255)), 255));
    }
    return peaks;
}

QByteArray wavPeaks(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    WavFormat f;
    if (!readWavFormat(file, f)) {
        return {};
    }
    const int bytesPerSample = f.bits / 8;
    if ((f.formatTag != 1 && f.formatTag != 3) || bytesPerSample < 1 || bytesPerSample * f.channels > f.blockAlign) {
        return {};
    }
    const qint64 frames = f.dataSize / f.blockAlign;
    if (frames <= 0) {
        return QByteArray(PEAK_COUNT, '\0');
    }
    // Read every frame of short files; for long ones, a window of frames in each of PEAK_COUNT * 2 slots
    constexpr int slots = PEAK_COUNT * 2;
    constexpr qint64 window = 2048;
    QList<float> values;
    values.reserve(slots);
    const bool readAll = frames <= slots * window;
    QByteArray buffer;
    for (int s = 0; s < slots; ++s) {
        const qint64 first = frames * s / slots;
        const qint64 last = frames * (s + 1) / slots;
        const qint64 count = readAll ? last - first : qMin(window, last - first);
        if (count <= 0) {
            values << 0;
            continue;
        }
        if (!file.seek(f.dataStart + first * f.blockAlign)) {
            break;
        }
        buffer = file.read(count * f.blockAlign);
        float peak = 0;
        const qint64 got = buffer.size() / f.blockAlign;
        for (qint64 frame = 0; frame < got; ++frame) {
            const char *p = buffer.constData() + frame * f.blockAlign;
            for (int c = 0; c < f.channels; ++c) {
                peak = qMax(peak, std::fabs(sampleAt(p + c * bytesPerSample, f)));
            }
        }
        values << peak;
    }
    return normalisePeaks(values);
}

QByteArray decodedPeaks(const QString &path)
{
    QAudioDecoder decoder;
    decoder.setSource(QUrl::fromLocalFile(path));
    QList<float> blocks;        // the loudest sample of every 1024 frames
    float blockPeak = 0;
    int blockFrames = 0;
    bool failed = false;
    QEventLoop loop;
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, &loop, [&] {
        const QAudioBuffer buffer = decoder.read();
        const QAudioFormat format = buffer.format();
        const int channels = format.channelCount();
        const int bytes = format.bytesPerSample();
        if (channels <= 0 || bytes <= 0) {
            return;
        }
        const char *data = buffer.constData<char>();
        const qsizetype frames = buffer.frameCount();
        for (qsizetype i = 0; i < frames; ++i) {
            for (int c = 0; c < channels; ++c) {
                const float v = std::fabs(format.normalizedSampleValue(data + (i * channels + c) * bytes));
                blockPeak = qMax(blockPeak, v);
            }
            if (++blockFrames == 1024) {
                blocks << blockPeak;
                blockPeak = 0;
                blockFrames = 0;
            }
        }
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &loop, &QEventLoop::quit);
    QObject::connect(&decoder, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), &loop, [&] {
        failed = true;
        loop.quit();
    });
    QTimer::singleShot(120000, &loop, [&] {     // a stuck decoder mustn't hold the queue forever
        failed = true;
        loop.quit();
    });
    decoder.start();
    loop.exec();
    decoder.stop();
    if (blockFrames > 0) {
        blocks << blockPeak;
    }
    if (failed && blocks.isEmpty()) {
        return {};
    }
    return normalisePeaks(blocks);
}

QByteArray computePeaks(const QString &path)
{
    const QString lower = path.toLower();
    if (lower.endsWith(QLatin1String(".wav")) || lower.endsWith(QLatin1String(".wave")) || lower.endsWith(QLatin1String(".bwf"))) {
        const QByteArray peaks = wavPeaks(path);
        if (!peaks.isEmpty()) {
            return peaks;
        }
    }
    return decodedPeaks(path);
}
