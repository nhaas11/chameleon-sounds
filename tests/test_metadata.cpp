// SPDX-License-Identifier: MIT
// Tests: WAV chunks (fmt, bext, iXML, LIST, acid), UCS names, keys and tempos in names, metadata CSVs,
// waveform peaks, and a scan plus searches of a small library.
#include "library.h"
#include "metadata.h"
#include "peaks.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstdio>

static int failures = 0;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #condition); \
            ++failures; \
        } \
    } while (0)

#define CHECK_EQ(actual, expected) \
    do { \
        const auto a_ = (actual); \
        const auto e_ = (expected); \
        if (!(a_ == e_)) { \
            std::fprintf(stderr, "FAILED line %d: %s\n  got:      %s\n  expected: %s\n", __LINE__, #actual, \
                         qPrintable(QVariant(a_).toString()), qPrintable(QVariant(e_).toString())); \
            ++failures; \
        } \
    } while (0)

static QByteArray le16(int v) { QByteArray b(2, 0); qToLittleEndian<quint16>(quint16(v), b.data()); return b; }
static QByteArray le32(quint32 v) { QByteArray b(4, 0); qToLittleEndian<quint32>(v, b.data()); return b; }

static QByteArray chunk(const char *id, const QByteArray &data)
{
    QByteArray c = QByteArray(id, 4) + le32(quint32(data.size())) + data;
    if (data.size() & 1) c += '\0';
    return c;
}

// A 16-bit stereo 48 kHz WAV of `seconds`, a sine whose loudness rises over the file, plus extra chunks
static void writeWav(const QString &path, double seconds, const QByteArray &extraChunks)
{
    const int rate = 48000, channels = 2;
    const int frames = int(seconds * rate);
    QByteArray fmt = le16(1) + le16(channels) + le32(rate) + le32(rate * channels * 2) + le16(channels * 2) + le16(16);
    QByteArray data;
    data.reserve(frames * channels * 2);
    for (int i = 0; i < frames; ++i) {
        const double level = double(i) / frames;
        const qint16 v = qint16(std::sin(i * 0.05) * 30000 * level);
        data += le16(v);
        data += le16(v);
    }
    const QByteArray body = QByteArray("WAVE") + chunk("fmt ", fmt) + extraChunks + chunk("data", data);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(QByteArray("RIFF") + le32(quint32(body.size())) + body);
}

static QByteArray bext(const QByteArray &description, const QByteArray &originator)
{
    QByteArray b(602, '\0');
    b.replace(0, description.size(), description);
    b.replace(256, originator.size(), originator);
    return chunk("bext", b);
}

static QByteArray acid(quint32 flags, int root, float tempo, quint32 beats)
{
    QByteArray a = le32(flags) + le16(root) + le16(0x8000) + le32(0) + le32(beats) + le16(4) + le16(4);
    QByteArray t(4, 0);
    memcpy(t.data(), &tempo, 4);
    return chunk("acid", a + t);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString root = tmp.path() + QStringLiteral("/Sounds");
    QDir().mkpath(root + QStringLiteral("/Vendor/Pack One"));
    QDir().mkpath(root + QStringLiteral("/Vendor/Loops"));

    // --- UCS names
    {
        const UcsName u = parseUcsName(QStringLiteral("AMBFarm_FARM-Day Ambience Farm Loop 01_Ocular_The Provence"));
        CHECK(u.valid);
        CHECK_EQ(u.catId, QStringLiteral("AMBFarm"));
        CHECK_EQ(u.fxName, QStringLiteral("FARM-Day Ambience Farm Loop 01"));
        CHECK_EQ(u.creator, QStringLiteral("Ocular"));
        CHECK_EQ(u.source, QStringLiteral("The Provence"));
        CHECK(!parseUcsName(QStringLiteral("Ghosthack-UFS3_In The Box_9")).valid);
        CHECK(!parseUcsName(QStringLiteral("Atmosphere 11_C")).valid);
        CHECK(!parseUcsName(QStringLiteral("Machine Start Left")).valid);
        CHECK(parseUcsName(QStringLiteral("RAIN_Soft, Car Roof, Loop_Ocular Sounds_Rain & Thunder_The Complete Ambiences Collection")).valid);
        CHECK(!parseUcsName(QStringLiteral("HIT_01")).valid);
        CHECK_EQ(soundLabel(QStringLiteral("RAIN_Soft, Car Roof, Loop_Ocular Sounds_Rain & Thunder")), QStringLiteral("Soft, Car Roof, Loop"));
        CHECK_EQ(soundLabel(QStringLiteral("AMBFarm_FARM-Day Ambience Farm Loop 01_Ocular_The Provence")), QStringLiteral("Day Ambience Farm Loop 01"));
    }

    // --- Keys and tempos in names
    {
        auto keyOf = [](const QString &name) {
            SoundInfo i;
            i.name = name;
            applyNameAndFolders(i, QString());
            return i.musicKey;
        };
        CHECK_EQ(keyOf(QStringLiteral("DSGNDron_Angellic, Choral, Strings, Loop, Key Fmin_Ocular Sounds_Granular Drones")), QStringLiteral("Fm"));
        CHECK_EQ(keyOf(QStringLiteral("Ghosthack - Alley A Minor 150bpm")), QStringLiteral("Am"));
        CHECK_EQ(keyOf(QStringLiteral("Atmosphere 11_C")), QStringLiteral("C"));
        CHECK_EQ(keyOf(QStringLiteral("Take A Breath")), QString());
        CHECK_EQ(keyOf(QStringLiteral("Glitch Off Left")), QString());
        SoundInfo i;
        i.name = QStringLiteral("Alley F Minor 140 BPM");
        applyNameAndFolders(i, QStringLiteral("Vendor/Pack"));
        CHECK_EQ(qRound(i.bpm), 140);
        CHECK_EQ(i.library, QStringLiteral("Pack"));
    }

    // --- CSV parsing
    {
        const auto rows = parseCsv(QStringLiteral("﻿a,b,c\n\"x, y\",\"say \"\"hi\"\"\",\"two\nlines\"\r\n1,,3\n"));
        CHECK_EQ(int(rows.size()), 3);
        CHECK_EQ(rows[0][0], QStringLiteral("a"));
        CHECK_EQ(rows[1][0], QStringLiteral("x, y"));
        CHECK_EQ(rows[1][1], QStringLiteral("say \"hi\""));
        CHECK_EQ(rows[1][2], QStringLiteral("two\nlines"));
        CHECK_EQ(rows[2][1], QString());
    }

    // --- WAV chunks
    const QString tagged = root + QStringLiteral("/Vendor/Pack One/Door Creak.wav");
    {
        const QByteArray ixml = "<?xml version=\"1.0\"?><BWFXML><USER><CATEGORY>DOORS</CATEGORY><SUBCATEGORY>WOOD</SUBCATEGORY>"
                                "<CATID>DOORWood</CATID><KEYWORDS>creak, old, hinge</KEYWORDS><LIBRARY>Haunted House</LIBRARY>"
                                "</USER></BWFXML>";
        const QByteArray info = QByteArray("INFO") + chunk("INAM", "Old door creak") + chunk("ICMT", "recorded in a barn");
        writeWav(tagged, 2.0, bext("Slow creak of an old wooden door", "Field Recorder") + chunk("iXML", ixml)
                 + chunk("LIST", info) + acid(0x02, 64, 0, 0));
        const SoundInfo i = readSound(tagged);
        CHECK_EQ(i.channels, 2);
        CHECK_EQ(i.sampleRate, 48000);
        CHECK_EQ(i.bitDepth, 16);
        CHECK(std::abs(i.durationMs - 2000) <= 1);
        CHECK_EQ(i.description, QStringLiteral("Slow creak of an old wooden door"));
        CHECK_EQ(i.category, QStringLiteral("DOORS"));
        CHECK_EQ(i.subcategory, QStringLiteral("WOOD"));
        CHECK_EQ(i.catId, QStringLiteral("DOORWood"));
        CHECK(i.keywords.contains(QStringLiteral("hinge")));
        CHECK_EQ(i.library, QStringLiteral("Haunted House"));
        CHECK_EQ(i.title, QStringLiteral("Old door creak"));
        CHECK_EQ(i.musicKey, QStringLiteral("E"));      // acid root note 64
    }
    const QString loop = root + QStringLiteral("/Vendor/Loops/DSGNDron_Dark Pulse Loop_Me_Test Drones.wav");
    writeWav(loop, 1.0, acid(0x00, 60, 120.0f, 4));
    {
        const SoundInfo i = readSound(loop);
        CHECK_EQ(qRound(i.bpm), 120);       // a loop: its tempo counts
    }
    const QString oneShot = root + QStringLiteral("/Vendor/Loops/Hit.wav");
    writeWav(oneShot, 0.5, acid(0x01, 60, 80.0f, 1));
    CHECK_EQ(readSound(oneShot).bpm, 0.0);      // a one-shot: its tempo means nothing

    // A metadata CSV next to the files wins over what's embedded
    {
        QFile csv(root + QStringLiteral("/Vendor/Loops/Test Drones Metadata Import.csv"));
        csv.open(QIODevice::WriteOnly);
        csv.write("Filename,Keywords,Description,Category,SubCategory,CatID,Library\n"
                  "\"DSGNDron_Dark Pulse Loop_Me_Test Drones.wav\",\"Pulse, Throb, Ominous\",Dark pulsing drone,DESIGNED,DRONE,DSGNDron,Test Drones\n");
    }
    QFile(root + QStringLiteral("/Vendor/archive.zip")).open(QIODevice::WriteOnly);

    // --- Peaks: the file gets louder towards the end
    {
        const QByteArray p = wavPeaks(tagged);
        CHECK_EQ(int(p.size()), PEAK_COUNT);
        CHECK(quint8(p[PEAK_COUNT - 1]) > 240);
        CHECK(quint8(p[PEAK_COUNT / 10]) < quint8(p[PEAK_COUNT / 2]));
        CHECK(quint8(p[PEAK_COUNT / 2]) < quint8(p[PEAK_COUNT - 1]));
    }

    // --- Search expressions
    CHECK_EQ(Library::ftsExpression(QStringLiteral("wind loop")), QStringLiteral("\"wind\"* AND \"loop\"*"));
    CHECK_EQ(Library::ftsExpression(QStringLiteral("impact -metal")), QStringLiteral("\"impact\"* NOT (\"metal\"*)"));
    CHECK_EQ(Library::ftsExpression(QStringLiteral("sci-fi")), QStringLiteral("(\"sci\"* AND \"fi\"*)"));
    CHECK_EQ(Library::ftsExpression(QStringLiteral("\" -")), QString());

    // --- A scan and searches
    {
        Library library(tmp.path() + QStringLiteral("/library.db"));
        library.setFolders({root});
        library.scanNow();
        CHECK_EQ(library.soundCount(), 3);
        CHECK(library.scanStatus().contains(QStringLiteral("1 zip")));

        auto names = [&](const QString &text) {
            SoundQuery q;
            q.text = text;
            QStringList found;
            for (const SoundRow &r : library.search(q)) found << r.info.name;
            return found;
        };
        CHECK_EQ(names(QStringLiteral("hinge")), QStringList{QStringLiteral("Door Creak")});            // iXML keywords
        CHECK_EQ(names(QStringLiteral("wooden door")), QStringList{QStringLiteral("Door Creak")});      // bext description
        CHECK_EQ(names(QStringLiteral("ominous")), QStringList{QStringLiteral("DSGNDron_Dark Pulse Loop_Me_Test Drones")});  // CSV
        CHECK_EQ(names(QStringLiteral("dron")).size(), 1);           // the CatID's subcategory part
        CHECK_EQ(names(QStringLiteral("pack one")), QStringList{QStringLiteral("Door Creak")});         // folder
        CHECK(names(QStringLiteral("vendor -door")).size() == 2);
        CHECK(names(QStringLiteral("nothing-like-this")).isEmpty());

        const SoundRow drone = library.search({QStringLiteral("ominous")}).value(0);
        CHECK_EQ(drone.info.description, QStringLiteral("Dark pulsing drone"));
        CHECK_EQ(drone.info.category, QStringLiteral("DESIGNED"));

        SoundQuery shortOnes;
        shortOnes.maxSeconds = 1;
        CHECK_EQ(int(library.search(shortOnes).size()), 2);
        SoundQuery within;
        within.within = root + QStringLiteral("/Vendor/Loops");
        CHECK_EQ(int(library.search(within).size()), 2);

        // An unchanged library: nothing read again; a removed file leaves the index
        library.scanNow();
        CHECK(!library.scanStatus().contains(QStringLiteral("new")));
        QFile::remove(oneShot);
        library.scanNow();
        CHECK_EQ(library.soundCount(), 2);
        CHECK(library.scanStatus().contains(QStringLiteral("1 removed")));
        CHECK(library.collections().size() >= 3);
    }

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("All metadata and library tests passed\n");
    return 0;
}
