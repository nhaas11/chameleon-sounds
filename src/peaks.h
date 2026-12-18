// SPDX-License-Identifier: MIT
// A sound's waveform as PEAK_COUNT loudness values (0-255), for drawing compact waveforms.
#pragma once

#include <QByteArray>
#include <QString>

constexpr int PEAK_COUNT = 600;

// PCM and float WAV files: reads short stretches spread over the file instead of all of it, so a
// long recording on a network drive costs a few megabytes, not hundreds. Empty if it isn't such a file.
QByteArray wavPeaks(const QString &path);

// Any format Qt Multimedia can decode (FFmpeg): decodes the whole file. Call from a worker thread
// with its own event loop. Empty if it can't be decoded.
QByteArray decodedPeaks(const QString &path);

// wavPeaks, else decodedPeaks
QByteArray computePeaks(const QString &path);

// Scales peaks so the loudest is full height (quiet sounds stay readable), on a square-root curve
QByteArray normalisePeaks(const QList<float> &values);
