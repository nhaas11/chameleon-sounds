// SPDX-License-Identifier: MIT
#include "metadata.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QXmlStreamReader>
#include <QtEndian>

#include <taglib/audioproperties.h>
#include <taglib/fileref.h>
#include <taglib/flacproperties.h>
#include <taglib/aiffproperties.h>
#include <taglib/tag.h>
#include <taglib/tpropertymap.h>
#include <taglib/wavproperties.h>

namespace {

QString fromTag(const TagLib::String &s)
{
    return QString::fromStdString(s.to8Bit(true)).trimmed();
}

void fill(QString &field, const QString &value)
{
    const QString v = value.simplified();
    if (field.isEmpty() && !v.isEmpty()) {
        field = v;
    }
}

void addWords(QString &field, const QString &value)
{
    const QString v = value.simplified();
    if (v.isEmpty() || field.contains(v, Qt::CaseInsensitive)) {
        return;
    }
    field = field.isEmpty() ? v : field + QStringLiteral(", ") + v;
}

// Text from a fixed-size chunk field: stops at the first NUL, Latin-1 if it isn't UTF-8
QString fixedText(const QByteArray &data, int offset, int length)
{
    QByteArray part = data.mid(offset, length);
    const int nul = part.indexOf('\0');
    if (nul >= 0) {
        part.truncate(nul);
    }
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8.decode(part);
    if (utf8.hasError()) {
        text = QString::fromLatin1(part);
    }
    return text.trimmed();
}

// iXML: the USER section of sound libraries (Soundminer, BaseHead, UCS tools) and a few standard fields
void readIxml(SoundInfo &info, const QByteArray &xml)
{
    QXmlStreamReader reader(xml);
    QStringList path;
    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            path << reader.name().toString().toUpper();
        } else if (token == QXmlStreamReader::EndElement) {
            if (!path.isEmpty()) {
                path.removeLast();
            }
        } else if (token == QXmlStreamReader::Characters && !reader.isWhitespace() && !path.isEmpty()) {
            const QString name = path.last();
            const QString text = reader.text().toString().trimmed();
            if (name == QLatin1String("USER") && text.contains(QLatin1Char(':'))) {
                // some tools write the USER section as "KEY: value" lines
                for (const QString &line : text.split(QLatin1Char('\n'))) {
                    const int colon = line.indexOf(QLatin1Char(':'));
                    if (colon <= 0) {
                        continue;
                    }
                    const QString key = line.left(colon).trimmed().toUpper();
                    const QString value = line.mid(colon + 1).trimmed();
                    if (key == QLatin1String("CATEGORY")) fill(info.category, value);
                    else if (key == QLatin1String("SUBCATEGORY")) fill(info.subcategory, value);
                    else if (key == QLatin1String("CATID")) fill(info.catId, value);
                    else if (key == QLatin1String("DESCRIPTION") || key == QLatin1String("FXNAME")) fill(info.description, value);
                    else if (key == QLatin1String("KEYWORDS")) addWords(info.keywords, value);
                    else if (key == QLatin1String("LIBRARY")) fill(info.library, value);
                }
                continue;
            }
            if (name == QLatin1String("CATEGORY")) fill(info.category, text);
            else if (name == QLatin1String("SUBCATEGORY")) fill(info.subcategory, text);
            else if (name == QLatin1String("CATID")) fill(info.catId, text);
            else if (name == QLatin1String("FXNAME") || name == QLatin1String("DESCRIPTION")
                     || name == QLatin1String("BWF_DESCRIPTION")) fill(info.description, text);
            else if (name == QLatin1String("KEYWORDS")) addWords(info.keywords, text);
            else if (name == QLatin1String("LIBRARY") || name == QLatin1String("SOURCE")) fill(info.library, text);
            else if (name == QLatin1String("TRACKTITLE")) fill(info.title, text);
            else if (name == QLatin1String("DESIGNER") || name == QLatin1String("MANUFACTURER")) fill(info.artist, text);
            else if (name == QLatin1String("NOTE") || name == QLatin1String("NOTES")) addWords(info.comment, text);
        }
    }
}

// XMP (Adobe's _PMX chunk): Dublin Core title, description and subject keywords, xmpDM genre, key, tempo
void readXmp(SoundInfo &info, const QByteArray &xml)
{
    QXmlStreamReader reader(xml);
    QStringList path;
    auto attribute = [&](const QXmlStreamAttributes &attrs, const QString &qualified) {
        for (const auto &a : attrs) {
            if (a.qualifiedName() == qualified) {
                return a.value().toString();
            }
        }
        return QString();
    };
    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if (token == QXmlStreamReader::StartElement) {
            path << reader.qualifiedName().toString();
            const auto attrs = reader.attributes();
            fill(info.genre, attribute(attrs, QStringLiteral("xmpDM:genre")));
            fill(info.musicKey, attribute(attrs, QStringLiteral("xmpDM:key")));
            fill(info.artist, attribute(attrs, QStringLiteral("xmpDM:artist")));
            fill(info.album, attribute(attrs, QStringLiteral("xmpDM:album")));
            const double tempo = attribute(attrs, QStringLiteral("xmpDM:tempo")).toDouble();
            if (info.bpm <= 0 && tempo > 0) {
                info.bpm = tempo;
            }
        } else if (token == QXmlStreamReader::EndElement) {
            if (!path.isEmpty()) {
                path.removeLast();
            }
        } else if (token == QXmlStreamReader::Characters && !reader.isWhitespace()) {
            const QString text = reader.text().toString();
            if (path.contains(QLatin1String("dc:title"))) fill(info.title, text);
            else if (path.contains(QLatin1String("dc:description"))) fill(info.description, text);
            else if (path.contains(QLatin1String("dc:subject"))) addWords(info.keywords, text);
            else if (!path.isEmpty() && path.last() == QLatin1String("xmpDM:genre")) fill(info.genre, text);
            else if (!path.isEmpty() && path.last() == QLatin1String("xmpDM:logComment")) addWords(info.comment, text);
        }
    }
}

// The RIFF chunks TagLib doesn't read: fmt (for files TagLib can't open), bext, iXML, _PMX and acid
void readRiffChunks(SoundInfo &info)
{
    QFile file(info.path);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray header = file.read(12);
    if (header.size() < 12 || (!header.startsWith("RIFF") && !header.startsWith("RF64")) || header.mid(8, 4) != "WAVE") {
        return;
    }
    qint64 dataSize = 0;
    int blockAlign = 0;
    while (true) {
        const QByteArray head = file.read(8);
        if (head.size() < 8) {
            break;
        }
        const QByteArray id = head.left(4);
        const quint32 size = qFromLittleEndian<quint32>(head.constData() + 4);
        const qint64 next = file.pos() + size + (size & 1);
        constexpr quint32 textLimit = 4 * 1024 * 1024;
        if (id == "fmt " && size >= 16) {
            const QByteArray fmt = file.read(16);
            if (fmt.size() < 16) break;
            if (info.channels == 0) info.channels = qFromLittleEndian<quint16>(fmt.constData() + 2);
            if (info.sampleRate == 0) info.sampleRate = int(qFromLittleEndian<quint32>(fmt.constData() + 4));
            blockAlign = qFromLittleEndian<quint16>(fmt.constData() + 12);
            if (info.bitDepth == 0) info.bitDepth = qFromLittleEndian<quint16>(fmt.constData() + 14);
        } else if (id == "data") {
            dataSize = size;
            if (size == 0xFFFFFFFF || next > file.size()) {
                break;      // RF64, or the data runs to the end of the file: no chunks after it
            }
        } else if (id == "bext" && size >= 256) {
            const QByteArray bext = file.read(qMin<quint32>(size, 602));
            fill(info.description, fixedText(bext, 0, 256));
            fill(info.artist, fixedText(bext, 256, 32));
        } else if (id == "iXML" && size < textLimit) {
            readIxml(info, file.read(size));
        } else if (id == "_PMX" && size < textLimit) {
            readXmp(info, file.read(size));
        } else if (id == "acid" && size >= 24) {
            const QByteArray acid = file.read(24);
            if (acid.size() < 24) break;
            const quint32 flags = qFromLittleEndian<quint32>(acid.constData());
            const int root = qFromLittleEndian<quint16>(acid.constData() + 4);
            const quint32 beats = qFromLittleEndian<quint32>(acid.constData() + 12);
            float tempo;
            memcpy(&tempo, acid.constData() + 20, 4);
            if ((flags & 0x02) && info.musicKey.isEmpty()) {
                info.musicKey = noteName(root);
            }
            if (!(flags & 0x01) && beats > 0 && tempo > 20 && tempo < 400 && info.bpm <= 0) {
                info.bpm = tempo;      // a loop, not a one-shot: its tempo means something
            }
        }
        if (!file.seek(next)) {
            break;
        }
    }
    if (info.durationMs == 0 && dataSize > 0 && blockAlign > 0 && info.sampleRate > 0) {
        info.durationMs = dataSize / blockAlign * 1000 / info.sampleRate;
    }
}

QString csvValue(const CsvRecord &record, std::initializer_list<const char *> names)
{
    for (const char *name : names) {
        const QString value = record.value(QString::fromLatin1(name)).trimmed();
        if (!value.isEmpty()) {
            return value;
        }
    }
    return QString();
}

} // namespace

bool isSoundFile(const QString &fileName)
{
    static const QSet<QString> types = {
        QStringLiteral("wav"), QStringLiteral("wave"), QStringLiteral("bwf"), QStringLiteral("aif"),
        QStringLiteral("aiff"), QStringLiteral("flac"), QStringLiteral("mp3"), QStringLiteral("ogg"),
        QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("m4a"), QStringLiteral("wv"),
    };
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    return dot > 0 && types.contains(fileName.mid(dot + 1).toLower());
}

QString noteName(int midiNote)
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (midiNote < 0 || midiNote > 127) {
        return QString();
    }
    return QString::fromLatin1(names[midiNote % 12]);
}

SoundInfo readSound(const QString &path)
{
    SoundInfo info;
    const QFileInfo fileInfo(path);
    info.path = path;
    info.name = fileInfo.completeBaseName();
    info.format = fileInfo.suffix().toLower();
    info.size = fileInfo.size();
    info.modified = fileInfo.lastModified().toSecsSinceEpoch();

    TagLib::FileRef ref(QFile::encodeName(path).constData(), true, TagLib::AudioProperties::Fast);
    if (!ref.isNull()) {
        if (const TagLib::Tag *tag = ref.tag()) {
            info.title = fromTag(tag->title());
            info.artist = fromTag(tag->artist());
            info.album = fromTag(tag->album());
            info.genre = fromTag(tag->genre());
            info.comment = fromTag(tag->comment());
        }
        const TagLib::PropertyMap props = ref.file()->properties();
        auto prop = [&](const char *key) {
            const auto it = props.find(key);
            return it == props.end() || it->second.isEmpty() ? QString() : fromTag(it->second.front());
        };
        fill(info.musicKey, prop("INITIALKEY"));
        fill(info.description, prop("DESCRIPTION"));
        fill(info.description, prop("SUBTITLE"));
        addWords(info.keywords, prop("KEYWORDS"));
        if (info.bpm <= 0) {
            info.bpm = prop("BPM").toDouble();
        }
        if (const TagLib::AudioProperties *audio = ref.audioProperties()) {
            info.durationMs = audio->lengthInMilliseconds();
            info.sampleRate = audio->sampleRate();
            info.channels = audio->channels();
            if (auto *wav = dynamic_cast<const TagLib::RIFF::WAV::Properties *>(audio)) {
                info.bitDepth = wav->bitsPerSample();
            } else if (auto *flac = dynamic_cast<const TagLib::FLAC::Properties *>(audio)) {
                info.bitDepth = flac->bitsPerSample();
            } else if (auto *aiff = dynamic_cast<const TagLib::RIFF::AIFF::Properties *>(audio)) {
                info.bitDepth = aiff->bitsPerSample();
            }
        }
    }
    readRiffChunks(info);
    return info;
}

UcsName parseUcsName(const QString &baseName)
{
    // CatID: the category's capital letters, then the subcategory capitalised (AMBFarm, DSGNDron, CREABeast)
    static const QRegularExpression catId(QStringLiteral("^[A-Z]{2,}[a-z][A-Za-z0-9]*$"));
    UcsName ucs;
    const QStringList parts = baseName.split(QLatin1Char('_'));
    // Some vendors use the category alone in capitals ("RAIN_Soft, Car Roof_Ocular Sounds_Rain & Thunder"):
    // accepted when all four parts are there, so "HIT_01" isn't taken for one
    static const QRegularExpression capitals(QStringLiteral("^[A-Z]{3,8}$"));
    const bool shortCatId = parts.size() >= 4 && capitals.match(parts[0]).hasMatch();
    if (parts.size() < 2 || !(catId.match(parts[0]).hasMatch() || shortCatId) || parts[1].trimmed().isEmpty()) {
        return ucs;
    }
    ucs.valid = true;
    ucs.catId = parts[0];
    ucs.fxName = parts[1].trimmed();
    if (parts.size() >= 3) ucs.creator = parts[2].trimmed();
    if (parts.size() >= 4) ucs.source = parts[3].trimmed();      // what vendors add after it isn't the SourceID
    return ucs;
}

QString soundLabel(const QString &baseName)
{
    const UcsName ucs = parseUcsName(baseName);
    if (!ucs.valid) {
        return baseName;
    }
    QString fx = ucs.fxName;
    static const QRegularExpression vendorPrefix(QStringLiteral("^[A-Z0-9 &]{2,}-(?=\\S)"));
    fx.remove(vendorPrefix);
    return fx.isEmpty() ? baseName : fx;
}

QList<QStringList> parseCsv(const QString &input)
{
    QString text = input;
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }
    QList<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"')) {
                    field += c;
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                field += c;
            }
        } else if (c == QLatin1Char('"')) {
            quoted = true;
        } else if (c == QLatin1Char(',')) {
            row << field;
            field.clear();
        } else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
            if (c == QLatin1Char('\r') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('\n')) {
                ++i;
            }
            row << field;
            field.clear();
            if (!(row.size() == 1 && row[0].isEmpty())) {
                rows << row;
            }
            row.clear();
        } else {
            field += c;
        }
    }
    if (!field.isEmpty() || !row.isEmpty()) {
        row << field;
        rows << row;
    }
    return rows;
}

QHash<QString, CsvRecord> readMetadataCsv(const QString &path)
{
    QHash<QString, CsvRecord> records;
    QFile file(path);
    if (file.size() > 64 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) {
        return records;
    }
    const QByteArray raw = file.readAll();
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8.decode(raw);
    if (utf8.hasError()) {
        text = QString::fromLatin1(raw);
    }
    const QList<QStringList> rows = parseCsv(text);
    if (rows.size() < 2) {
        return records;
    }
    QStringList header;
    for (const QString &name : rows[0]) {
        header << name.trimmed().toLower();
    }
    const int fileColumn = header.indexOf(QStringLiteral("filename"));
    const bool useful = header.contains(QStringLiteral("keywords")) || header.contains(QStringLiteral("description"))
        || header.contains(QStringLiteral("category"));
    if (fileColumn < 0 || !useful) {
        return records;
    }
    for (int r = 1; r < rows.size(); ++r) {
        const QStringList &row = rows[r];
        if (fileColumn >= row.size() || row[fileColumn].trimmed().isEmpty()) {
            continue;
        }
        CsvRecord record;
        for (int c = 0; c < header.size() && c < row.size(); ++c) {
            if (!row[c].trimmed().isEmpty()) {
                record.insert(header[c], row[c]);
            }
        }
        records.insert(QFileInfo(row[fileColumn].trimmed()).fileName().toLower(), record);
    }
    return records;
}

void applyCsvRecord(SoundInfo &info, const CsvRecord &record)
{
    // The library's own metadata is better than what's embedded (often empty or generic): it goes first
    auto prefer = [](QString &field, const QString &value) {
        if (!value.simplified().isEmpty()) {
            field = value.simplified();
        }
    };
    prefer(info.description, csvValue(record, {"description", "bwdescription", "fxname"}));
    prefer(info.category, csvValue(record, {"category"}));
    prefer(info.subcategory, csvValue(record, {"subcategory"}));
    prefer(info.catId, csvValue(record, {"catid"}));
    prefer(info.library, csvValue(record, {"library", "cdtitle", "source"}));
    prefer(info.title, csvValue(record, {"tracktitle", "title"}));
    fill(info.artist, csvValue(record, {"artist", "designer", "publisher", "manufacturer"}));
    QString words = csvValue(record, {"keywords"});
    if (!words.isEmpty()) {
        info.keywords.clear();
        addWords(info.keywords, words);
    }
    addWords(info.keywords, csvValue(record, {"vendorcategory"}));
    const QString notes = csvValue(record, {"notes"});
    if (notes != words) {
        addWords(info.comment, notes);
    }
    if (info.bpm <= 0) {
        info.bpm = csvValue(record, {"bpm", "tempo"}).toDouble();
    }
    fill(info.musicKey, csvValue(record, {"key", "musicalkey"}));
}

void applyNameAndFolders(SoundInfo &info, const QString &relativeFolder)
{
    const UcsName ucs = parseUcsName(info.name);
    if (ucs.valid) {
        fill(info.catId, ucs.catId);
        QString fx = ucs.fxName;
        // vendors sometimes put their own category first: "FARM-Day Ambience Farm Loop 01"
        static const QRegularExpression vendorPrefix(QStringLiteral("^[A-Z0-9 &]{2,}-(?=\\S)"));
        fx.remove(vendorPrefix);
        fill(info.description, fx);
        fill(info.library, ucs.source);
        fill(info.artist, ucs.creator);
    }
    if (info.bpm <= 0) {
        static const QRegularExpression bpm(QStringLiteral("(?<![0-9])([0-9]{2,3}(?:\\.[0-9]+)?)\\s*bpm"),
                                            QRegularExpression::CaseInsensitiveOption);
        const auto m = bpm.match(info.name);
        if (m.hasMatch()) {
            info.bpm = m.captured(1).toDouble();
        }
    }
    if (info.musicKey.isEmpty()) {
        // "Key Fmin", "A Minor 150bpm", "Atmosphere 11_C" — but not the "A" of "Take A Breath"
        static const QRegularExpression keyWord(QStringLiteral("\\bkey\\s+([A-G][#b]?)\\s?(min|minor|maj|major|m)?\\b"),
                                                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression withMode(
            QStringLiteral("(?:^|[\\s_(\\-])([A-G][#b]?)\\s?((?i:minor|min|major|maj)|m)(?=$|[\\s_).\\-])"));
        static const QRegularExpression suffix(QStringLiteral("_([A-G][#b]?)(m?)$"));
        auto m = keyWord.match(info.name);
        if (!m.hasMatch()) {
            m = withMode.match(info.name);
        }
        if (!m.hasMatch()) {
            m = suffix.match(info.name);
        }
        if (m.hasMatch()) {
            const QString mode = m.captured(2).toLower();
            info.musicKey = m.captured(1) + (mode.startsWith(QLatin1Char('m')) && !mode.startsWith(QLatin1String("maj")) ? QStringLiteral("m") : QString());
        }
    }
    // Some files put a whole sentence in the category field: that's a description, not a category
    if (info.category.size() > 32) {
        fill(info.description, info.category);
        addWords(info.keywords, info.category);
        info.category.clear();
    }
    if (info.subcategory.size() > 32) {
        addWords(info.keywords, info.subcategory);
        info.subcategory.clear();
    }
    // The folders say what pack and kind of sound it is: searchable, and the collection when nothing else says
    const QStringList folders = relativeFolder.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (info.library.isEmpty() && folders.size() >= 2) {
        info.library = folders[1];
    }
}
