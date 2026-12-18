// SPDX-License-Identifier: MIT
#include "soundmodel.h"

#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>

SoundModel::SoundModel(Library *library, QObject *parent)
    : QAbstractListModel(parent)
    , m_library(library)
{
    m_reloadTimer.setSingleShot(true);
    connect(&m_reloadTimer, &QTimer::timeout, this, &SoundModel::reload);
    // While a scan runs the index changes every few seconds: reload without losing the user's place
    connect(m_library, &Library::indexChanged, this, [this] { scheduleReload(400); });
    reload();
}

int SoundModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

qreal SoundModel::hueFor(const QString &name)
{
    static const int hues[] = {165, 200, 228, 262, 292, 328, 0, 24, 44, 84, 128, 186};
    const QString key = name.trimmed().toUpper();
    if (key.isEmpty()) {
        return hues[0] / 360.0;
    }
    // FNV-1a: the same name gets the same colour every time
    quint32 h = 2166136261u;
    for (const QChar c : key) {
        h = (h ^ c.unicode()) * 16777619u;
    }
    return hues[h % 12] / 360.0;
}

QString SoundModel::colourKey(const SoundRow &r)
{
    if (!r.info.category.isEmpty()) {
        return r.info.category;
    }
    // The category letters of a CatID: AMB of AMBFarm, DSGN of DSGNDron; all of RAIN
    static const QRegularExpression category(QStringLiteral("^([A-Z]{2,})(?=[A-Z][a-z])|^([A-Z]{3,})$"));
    const auto m = category.match(r.info.catId);
    if (m.hasMatch()) {
        return m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
    }
    return r.info.library.isEmpty() ? r.folder.section(QLatin1Char('/'), 0, 1) : r.info.library;
}

QString SoundModel::durationText(qint64 ms)
{
    if (ms <= 0) {
        return QStringLiteral("–");
    }
    if (ms < 10000) {
        return QStringLiteral("%1 s").arg(QLocale().toString(ms / 1000.0, 'f', 1));
    }
    const qint64 s = (ms + 500) / 1000;
    if (s >= 3600) {
        return QStringLiteral("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QLatin1Char('0')).arg(s % 60, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString SoundModel::formatText(const SoundInfo &i)
{
    QStringList parts = {i.format.toUpper()};
    if (i.bitDepth > 0 && i.sampleRate > 0) {
        parts << QStringLiteral("%1/%2").arg(i.bitDepth).arg(QLocale().toString(i.sampleRate / 1000.0, 'g', 4));
    } else if (i.sampleRate > 0) {
        parts << QStringLiteral("%1 kHz").arg(QLocale().toString(i.sampleRate / 1000.0, 'g', 4));
    }
    if (i.channels == 1) parts << QStringLiteral("Mono");
    else if (i.channels == 2) parts << QStringLiteral("Stereo");
    else if (i.channels > 2) parts << QStringLiteral("%1 ch").arg(i.channels);
    return parts.join(QLatin1Char(' '));
}

QVariant SoundModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return {};
    }
    const SoundRow &r = m_rows[index.row()];
    const SoundInfo &i = r.info;
    switch (role) {
    case IdRole: return r.id;
    case PathRole: return i.path;
    case Qt::DisplayRole:
    case NameRole: return i.name;
    case LabelRole: return soundLabel(i.name);
    case FolderRole: return r.folder;
    case CollectionRole: return i.library;
    case DescriptionRole: {
        // The most useful line under the name: a description that isn't just the name again
        const QString label = soundLabel(i.name);
        if (!i.description.isEmpty() && !label.contains(i.description, Qt::CaseInsensitive)
            && !i.description.contains(label, Qt::CaseInsensitive)) {
            return i.description;
        }
        if (!i.keywords.isEmpty() && i.keywords.compare(label, Qt::CaseInsensitive) != 0) return i.keywords;
        // The pack is in the chip already: just the vendor (the top folder) then
        const QString vendor = r.folder.section(QLatin1Char('/'), 0, 0);
        if (!i.library.isEmpty() && !vendor.isEmpty() && !vendor.contains(i.library, Qt::CaseInsensitive)) {
            return vendor;
        }
        return QString(r.folder).replace(QLatin1Char('/'), QStringLiteral(" › "));
    }
    case CategoryRole: {
        auto nice = [](const QString &text) {
            if (text != text.toUpper()) {
                return text;        // already mixed case: as the library wrote it
            }
            QStringList words = text.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            for (QString &w : words) {
                if (w.size() <= 2 && w != QLatin1String("of")) w = w.toUpper();
                else w[0] = w[0].toUpper();
            }
            return words.join(QLatin1Char(' '));
        };
        QStringList parts = {nice(i.category), nice(i.subcategory)};
        parts.removeAll(QString());
        if (parts.size() == 2 && parts[0].compare(parts[1], Qt::CaseInsensitive) == 0) parts.removeLast();
        return parts.join(QStringLiteral(" › "));
    }
    case DurationRole: return i.durationMs;
    case DurationTextRole: return durationText(i.durationMs);
    case FormatRole: return i.format;
    case FormatTextRole: return formatText(i);
    case ChannelsRole: return i.channels;
    case KeyRole: return i.musicKey;
    case BpmRole: return i.bpm > 0 ? QVariant(qRound(i.bpm)) : QVariant();
    case FileUrlRole: return QUrl::fromLocalFile(i.path);
    case HueRole: return hueFor(colourKey(r));
    }
    return {};
}

QHash<int, QByteArray> SoundModel::roleNames() const
{
    return {
        {IdRole, "soundId"}, {PathRole, "path"}, {NameRole, "name"}, {LabelRole, "label"}, {FolderRole, "folder"},
        {CollectionRole, "collection"}, {DescriptionRole, "description"}, {CategoryRole, "category"},
        {DurationRole, "duration"}, {DurationTextRole, "durationText"}, {FormatRole, "format"},
        {FormatTextRole, "formatText"}, {ChannelsRole, "channels"}, {KeyRole, "musicKey"}, {BpmRole, "bpm"},
        {FileUrlRole, "fileUrl"}, {HueRole, "hue"},
    };
}

void SoundModel::setText(const QString &text)
{
    if (text != m_query.text) {
        m_query.text = text;
        Q_EMIT queryChanged();
        scheduleReload();
    }
}

void SoundModel::setFormat(const QString &format)
{
    if (format != m_query.format) {
        m_query.format = format;
        Q_EMIT queryChanged();
        scheduleReload(0);
    }
}

void SoundModel::setChannels(int channels)
{
    if (channels != m_query.channels) {
        m_query.channels = channels;
        Q_EMIT queryChanged();
        scheduleReload(0);
    }
}

void SoundModel::setLength(int length)
{
    if (length == m_length) {
        return;
    }
    m_length = length;
    static const double limits[][2] = {{0, 0}, {0, 1}, {1, 5}, {5, 30}, {30, 0}};
    const int i = qBound(0, length, 4);
    m_query.minSeconds = limits[i][0];
    m_query.maxSeconds = limits[i][1];
    Q_EMIT queryChanged();
    scheduleReload(0);
}

void SoundModel::setWithin(const QString &folder)
{
    if (folder != m_query.within) {
        m_query.within = folder;
        Q_EMIT queryChanged();
        scheduleReload(0);
    }
}

void SoundModel::setSort(int sort)
{
    if (sort != int(m_query.sort)) {
        m_query.sort = SoundQuery::Sort(qBound(0, sort, 4));
        Q_EMIT queryChanged();
        scheduleReload(0);
    }
}

bool SoundModel::filtered() const
{
    return !m_query.format.isEmpty() || m_query.channels != 0 || m_length != 0;
}

void SoundModel::clearFilters()
{
    m_query.format.clear();
    m_query.channels = 0;
    m_length = 0;
    m_query.minSeconds = m_query.maxSeconds = 0;
    Q_EMIT queryChanged();
    scheduleReload(0);
}

void SoundModel::scheduleReload(int delay)
{
    m_reloadTimer.start(delay);
}

void SoundModel::reload()
{
    QList<SoundRow> rows = m_library->search(m_query);
    // Unchanged results (a scan found nothing new here): keep the view exactly as it is
    bool same = rows.size() == m_rows.size();
    for (qsizetype i = 0; same && i < rows.size(); ++i) {
        same = rows[i].id == m_rows[i].id && rows[i].info.modified == m_rows[i].info.modified
            && rows[i].info.description == m_rows[i].info.description;
    }
    if (same) {
        return;
    }
    beginResetModel();
    m_rows = std::move(rows);
    endResetModel();
    Q_EMIT countChanged();
    Q_EMIT reloaded();
}

QVariantMap SoundModel::details(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return {};
    }
    const SoundRow &r = m_rows[row];
    const SoundInfo &i = r.info;
    QVariantList fields;
    auto add = [&](const QString &label, const QString &value) {
        if (!value.trimmed().isEmpty()) {
            fields << QVariantMap{{QStringLiteral("label"), label}, {QStringLiteral("value"), value}};
        }
    };
    add(QStringLiteral("Description"), i.description);
    add(QStringLiteral("Title"), i.title);
    add(QStringLiteral("Category"), data(index(row), CategoryRole).toString());
    add(QStringLiteral("CatID"), i.catId);
    add(QStringLiteral("Keywords"), i.keywords);
    add(QStringLiteral("Library"), i.library);
    add(QStringLiteral("Artist"), i.artist);
    add(QStringLiteral("Album"), i.album);
    add(QStringLiteral("Genre"), i.genre);
    add(QStringLiteral("Comment"), i.comment);
    add(QStringLiteral("Key"), i.musicKey);
    add(QStringLiteral("Tempo"), i.bpm > 0 ? QStringLiteral("%1 BPM").arg(qRound(i.bpm)) : QString());
    add(QStringLiteral("Length"), durationText(i.durationMs));
    add(QStringLiteral("Format"), formatText(i));
    add(QStringLiteral("Size"), QLocale().formattedDataSize(i.size));
    add(QStringLiteral("Folder"), QDir::toNativeSeparators(QFileInfo(i.path).absolutePath()));
    add(QStringLiteral("File"), QFileInfo(i.path).fileName());
    return {{QStringLiteral("name"), soundLabel(i.name)}, {QStringLiteral("path"), i.path}, {QStringLiteral("collection"), i.library},
            {QStringLiteral("duration"), i.durationMs}, {QStringLiteral("hue"), hueFor(colourKey(r))},
            {QStringLiteral("fields"), fields}};
}

int SoundModel::indexOfPath(const QString &path) const
{
    for (qsizetype i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].info.path == path) {
            return int(i);
        }
    }
    return -1;
}
