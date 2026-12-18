// SPDX-License-Identifier: MIT
// Reading what a sound file says about itself: tags, broadcast-wave and iXML chunks, UCS file names,
// and the "metadata import" CSV files sound libraries ship next to their files.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

struct SoundInfo {
    QString path;
    QString name;           // file name without extension
    QString format;         // wav, flac, mp3...
    qint64 size = 0;
    qint64 modified = 0;    // seconds since the epoch
    qint64 durationMs = 0;
    int sampleRate = 0;
    int bitDepth = 0;
    int channels = 0;
    QString title, artist, album, genre, comment;
    QString description, category, subcategory, catId, library, keywords, musicKey;
    double bpm = 0;
};

// The audio file types the library indexes
bool isSoundFile(const QString &fileName);

// Everything the file itself says (TagLib tags and properties, then the WAV chunks TagLib doesn't read)
SoundInfo readSound(const QString &path);

// UCS file names: CatID_FXName_CreatorID_SourceID, e.g. "AMBFarm_Day Ambience Farm Loop 01_Ocular_The Provence"
struct UcsName {
    bool valid = false;
    QString catId, fxName, creator, source;
};
UcsName parseUcsName(const QString &baseName);

// What to call a sound in the list: the FXName part of a UCS name, else the file name
QString soundLabel(const QString &baseName);

// One row of a sound library's metadata CSV (Soundminer-style "Metadata Import" files)
using CsvRecord = QHash<QString, QString>;     // column name (lower case) -> value

// Parses CSV text (quoted fields, commas and line breaks inside quotes, a byte-order mark)
QList<QStringList> parseCsv(const QString &text);

// Reads a metadata CSV: file name (lower case) -> record. Empty when the file isn't one
// (it needs a "Filename" column and at least one of Keywords, Description, Category).
QHash<QString, CsvRecord> readMetadataCsv(const QString &path);

// Fills empty fields of info from a CSV record (the library's own metadata wins over guesses)
void applyCsvRecord(SoundInfo &info, const CsvRecord &record);

// Fills what's still empty from the file name (UCS parts, "120 BPM", "Key Fmin") and its folders
void applyNameAndFolders(SoundInfo &info, const QString &relativeFolder);

QString noteName(int midiNote);
