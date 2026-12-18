// SPDX-License-Identifier: MIT
#include "library.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QtConcurrent>

namespace {

constexpr int SCHEMA_VERSION = 4;

const char *SOUND_COLUMNS =
    "root, path, folder, name, format, size, mtime, duration, rate, bits, channels, title, artist, album, genre, "
    "comment, description, category, subcategory, catid, library, keywords, musickey, bpm, tags";

QSqlDatabase connectTo(const QString &path, const QString &name)
{
    QSqlDatabase db = QSqlDatabase::contains(name) ? QSqlDatabase::database(name)
                                                   : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    if (!db.isOpen()) {
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=10000"));
        db.open();
        QSqlQuery q(db);
        q.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
        q.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    }
    return db;
}

// A CatID split into its category and subcategory parts, so "DSGNDron" is found by "dron..." and "dsgn"
QString splitCatId(const QString &catId)
{
    static const QRegularExpression parts(QStringLiteral("^([A-Z]+)([A-Z][a-z].*)$"));
    const auto m = parts.match(catId);
    return m.hasMatch() ? m.captured(1) + QLatin1Char(' ') + m.captured(2) : catId;
}

QString searchTags(const SoundInfo &i)
{
    QStringList tags = {i.keywords, i.subcategory, i.catId, splitCatId(i.catId), i.library, i.comment, i.musicKey, i.format};
    if (i.bpm > 0) {
        tags << QStringLiteral("%1bpm").arg(qRound(i.bpm));
    }
    tags.removeAll(QString());
    return tags.join(QLatin1Char(' '));
}

SoundRow rowFrom(const QSqlQuery &q)
{
    SoundRow r;
    int c = 0;
    r.id = q.value(c++).toLongLong();
    r.root = q.value(c++).toString();
    r.info.path = q.value(c++).toString();
    r.folder = q.value(c++).toString();
    SoundInfo &i = r.info;
    i.name = q.value(c++).toString();
    i.format = q.value(c++).toString();
    i.size = q.value(c++).toLongLong();
    i.modified = q.value(c++).toLongLong();
    i.durationMs = q.value(c++).toLongLong();
    i.sampleRate = q.value(c++).toInt();
    i.bitDepth = q.value(c++).toInt();
    i.channels = q.value(c++).toInt();
    i.title = q.value(c++).toString();
    i.artist = q.value(c++).toString();
    i.album = q.value(c++).toString();
    i.genre = q.value(c++).toString();
    i.comment = q.value(c++).toString();
    i.description = q.value(c++).toString();
    i.category = q.value(c++).toString();
    i.subcategory = q.value(c++).toString();
    i.catId = q.value(c++).toString();
    i.library = q.value(c++).toString();
    i.keywords = q.value(c++).toString();
    i.musicKey = q.value(c++).toString();
    i.bpm = q.value(c++).toDouble();
    return r;
}

const char *SELECT_ROW =
    "SELECT s.id, s.root, s.path, s.folder, s.name, s.format, s.size, s.mtime, s.duration, s.rate, s.bits, s.channels, "
    "s.title, s.artist, s.album, s.genre, s.comment, s.description, s.category, s.subcategory, s.catid, s.library, "
    "s.keywords, s.musickey, s.bpm FROM sounds s";

} // namespace

Library::Library(const QString &databasePath, QObject *parent)
    : QObject(parent)
    , m_databasePath(databasePath)
    , m_connection(QStringLiteral("library-%1").arg(quintptr(this)))
{
    if (m_databasePath.isEmpty()) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/chameleon-sounds");
        QDir().mkpath(dir);
        m_databasePath = dir + QStringLiteral("/library.db");
        m_folders = QSettings().value(QStringLiteral("library/folders")).toStringList();
    }
    openDatabase();
}

Library::~Library()
{
    m_stop = true;
    m_scan.waitForFinished();
    QSqlDatabase::database(m_connection).close();
    QSqlDatabase::removeDatabase(m_connection);
}

void Library::openDatabase()
{
    QSqlDatabase db = connectTo(m_databasePath, m_connection);
    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA user_version"));
    const int version = q.next() ? q.value(0).toInt() : 0;
    if (version == SCHEMA_VERSION) {
        return;
    }
    // A new or older index: (re)create it; a scan fills it again
    const QStringList statements = {
        QStringLiteral("DROP TABLE IF EXISTS sounds_fts"),
        QStringLiteral("DROP TABLE IF EXISTS sounds"),
        QStringLiteral("DROP TABLE IF EXISTS csvfiles"),
        QStringLiteral("CREATE TABLE sounds (id INTEGER PRIMARY KEY, root TEXT NOT NULL, path TEXT NOT NULL UNIQUE, "
                       "folder TEXT, name TEXT, format TEXT, size INTEGER, mtime INTEGER, duration INTEGER, rate INTEGER, "
                       "bits INTEGER, channels INTEGER, title TEXT, artist TEXT, album TEXT, genre TEXT, comment TEXT, "
                       "description TEXT, category TEXT, subcategory TEXT, catid TEXT, library TEXT, keywords TEXT, "
                       "musickey TEXT, bpm REAL, tags TEXT)"),
        QStringLiteral("CREATE INDEX sounds_root ON sounds(root)"),
        QStringLiteral("CREATE TABLE csvfiles (path TEXT PRIMARY KEY, mtime INTEGER)"),
        QStringLiteral("CREATE VIRTUAL TABLE sounds_fts USING fts5(name, folder, title, artist, album, genre, description, "
                       "category, tags, content='sounds', content_rowid='id', "
                       "tokenize='unicode61 remove_diacritics 2', prefix='2 3')"),
        QStringLiteral("CREATE TRIGGER sounds_ai AFTER INSERT ON sounds BEGIN "
                       "INSERT INTO sounds_fts(rowid, name, folder, title, artist, album, genre, description, category, tags) "
                       "VALUES (new.id, new.name, new.folder, new.title, new.artist, new.album, new.genre, new.description, "
                       "ifnull(new.category, '') || ' ' || ifnull(new.subcategory, ''), new.tags); END"),
        QStringLiteral("CREATE TRIGGER sounds_ad AFTER DELETE ON sounds BEGIN "
                       "INSERT INTO sounds_fts(sounds_fts, rowid, name, folder, title, artist, album, genre, description, "
                       "category, tags) VALUES ('delete', old.id, old.name, old.folder, old.title, old.artist, old.album, "
                       "old.genre, old.description, ifnull(old.category, '') || ' ' || ifnull(old.subcategory, ''), old.tags); END"),
        QStringLiteral("CREATE TRIGGER sounds_au AFTER UPDATE ON sounds BEGIN "
                       "INSERT INTO sounds_fts(sounds_fts, rowid, name, folder, title, artist, album, genre, description, "
                       "category, tags) VALUES ('delete', old.id, old.name, old.folder, old.title, old.artist, old.album, "
                       "old.genre, old.description, ifnull(old.category, '') || ' ' || ifnull(old.subcategory, ''), old.tags); "
                       "INSERT INTO sounds_fts(rowid, name, folder, title, artist, album, genre, description, category, tags) "
                       "VALUES (new.id, new.name, new.folder, new.title, new.artist, new.album, new.genre, new.description, "
                       "ifnull(new.category, '') || ' ' || ifnull(new.subcategory, ''), new.tags); END"),
        QStringLiteral("PRAGMA user_version = %1").arg(SCHEMA_VERSION),
    };
    for (const QString &statement : statements) {
        if (!q.exec(statement)) {
            qWarning("Library: %s: %s", qPrintable(statement.left(60)), qPrintable(q.lastError().text()));
        }
    }
}

int Library::soundCount() const
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.exec(QStringLiteral("SELECT count(*) FROM sounds"));
    return q.next() ? q.value(0).toInt() : 0;
}

QVariantList Library::collections() const
{
    // Each library folder, its folders, and their folders (vendor, then pack), with how many sounds each holds
    struct Entry { QString path, label; int depth; int count; };
    QMap<QString, Entry> entries;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.exec(QStringLiteral("SELECT root, folder, count(*) FROM sounds GROUP BY root, folder"));
    while (q.next()) {
        const QString root = q.value(0).toString();
        const QStringList parts = q.value(1).toString().split(QLatin1Char('/'), Qt::SkipEmptyParts);
        const int count = q.value(2).toInt();
        auto add = [&](const QString &path, const QString &label, int depth) {
            auto it = entries.find(path);
            if (it == entries.end()) {
                it = entries.insert(path, Entry{path, label, depth, 0});
            }
            it->count += count;
        };
        add(root, QDir(root).dirName(), 0);
        if (parts.size() >= 1) add(root + QLatin1Char('/') + parts[0], parts[0], 1);
        if (parts.size() >= 2) {
            // "Ghosthack - Cinematic Essentials" under "Ghosthack": just "Cinematic Essentials"
            QString label = parts[1];
            static const QRegularExpression separator(QStringLiteral("^[\\s\\-–_:]+"));
            if (label.startsWith(parts[0], Qt::CaseInsensitive) && label.size() > parts[0].size() + 2) {
                const QString rest = label.mid(parts[0].size()).remove(separator);
                if (!rest.isEmpty() && rest != label.mid(parts[0].size())) {
                    label = rest;
                }
            }
            add(root + QLatin1Char('/') + parts[0] + QLatin1Char('/') + parts[1], label, 2);
        }
    }
    QVariantList list;
    for (const Entry &e : std::as_const(entries)) {
        list << QVariantMap{{QStringLiteral("path"), e.path}, {QStringLiteral("label"), e.label},
                            {QStringLiteral("depth"), e.depth}, {QStringLiteral("count"), e.count}};
    }
    return list;
}

QStringList Library::formats() const
{
    QStringList list;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.exec(QStringLiteral("SELECT DISTINCT format FROM sounds ORDER BY format"));
    while (q.next()) {
        list << q.value(0).toString();
    }
    return list;
}

QString Library::ftsExpression(const QString &text)
{
    static const QRegularExpression wordChars(QStringLiteral("[^\\p{L}\\p{N}]+"));
    QStringList include, exclude;
    for (QString token : text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) {
        const bool negative = token.startsWith(QLatin1Char('-')) && token.size() > 1;
        if (negative) {
            token.remove(0, 1);
        }
        QStringList pieces;
        for (const QString &piece : token.split(wordChars, Qt::SkipEmptyParts)) {
            pieces << QStringLiteral("\"%1\"*").arg(piece);
        }
        if (pieces.isEmpty()) {
            continue;
        }
        (negative ? exclude : include) << (pieces.size() == 1 ? pieces[0] : QLatin1Char('(') + pieces.join(QLatin1String(" AND ")) + QLatin1Char(')'));
    }
    if (include.isEmpty()) {
        return QString();
    }
    QString expression = include.join(QLatin1String(" AND "));
    if (!exclude.isEmpty()) {
        expression += QLatin1String(" NOT (") + exclude.join(QLatin1String(" OR ")) + QLatin1Char(')');
    }
    return expression;
}

QList<SoundRow> Library::search(const SoundQuery &query) const
{
    const QString fts = ftsExpression(query.text);
    QString sql = QString::fromLatin1(SELECT_ROW);
    QStringList where;
    if (!fts.isEmpty()) {
        sql += QStringLiteral(" JOIN sounds_fts f ON f.rowid = s.id");
        where << QStringLiteral("sounds_fts MATCH :fts");
    }
    if (!query.format.isEmpty()) where << QStringLiteral("s.format = :format");
    if (query.channels == 1) where << QStringLiteral("s.channels = 1");
    if (query.channels == 2) where << QStringLiteral("s.channels = 2");
    if (query.channels == 3) where << QStringLiteral("s.channels > 2");
    if (query.minSeconds > 0) where << QStringLiteral("s.duration >= :min");
    if (query.maxSeconds > 0) where << QStringLiteral("s.duration <= :max");
    if (!query.within.isEmpty()) where << QStringLiteral("substr(s.path, 1, length(:within) + 1) = :within || '/'");
    if (!where.isEmpty()) {
        sql += QStringLiteral(" WHERE ") + where.join(QLatin1String(" AND "));
    }
    switch (query.sort) {
    case SoundQuery::Best:
        sql += fts.isEmpty() ? QStringLiteral(" ORDER BY s.path COLLATE NOCASE")
                             : QStringLiteral(" ORDER BY bm25(sounds_fts, 5.0, 1.0, 3.0, 1.0, 1.0, 1.0, 3.0, 2.0, 2.0)");
        break;
    case SoundQuery::Name: sql += QStringLiteral(" ORDER BY s.name COLLATE NOCASE"); break;
    case SoundQuery::Shortest: sql += QStringLiteral(" ORDER BY s.duration, s.name COLLATE NOCASE"); break;
    case SoundQuery::Longest: sql += QStringLiteral(" ORDER BY s.duration DESC, s.name COLLATE NOCASE"); break;
    case SoundQuery::Newest: sql += QStringLiteral(" ORDER BY s.mtime DESC, s.name COLLATE NOCASE"); break;
    }
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.setForwardOnly(true);
    q.prepare(sql);
    if (!fts.isEmpty()) q.bindValue(QStringLiteral(":fts"), fts);
    if (!query.format.isEmpty()) q.bindValue(QStringLiteral(":format"), query.format);
    if (query.minSeconds > 0) q.bindValue(QStringLiteral(":min"), qint64(query.minSeconds * 1000));
    if (query.maxSeconds > 0) q.bindValue(QStringLiteral(":max"), qint64(query.maxSeconds * 1000));
    if (!query.within.isEmpty()) q.bindValue(QStringLiteral(":within"), query.within);
    QList<SoundRow> rows;
    if (!q.exec()) {
        qWarning("Library search: %s", qPrintable(q.lastError().text()));
        return rows;
    }
    while (q.next()) {
        rows << rowFrom(q);
    }
    return rows;
}

SoundRow Library::sound(qint64 id) const
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QString::fromLatin1(SELECT_ROW) + QStringLiteral(" WHERE s.id = ?"));
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        return rowFrom(q);
    }
    return {};
}

void Library::setFolders(const QStringList &folders)
{
    m_folders = folders;
    Q_EMIT foldersChanged();
}

void Library::saveFolders()
{
    QSettings().setValue(QStringLiteral("library/folders"), m_folders);
    Q_EMIT foldersChanged();
}

void Library::addFolder(const QString &pathOrUrl, bool scan)
{
    const QUrl url(pathOrUrl);
    QString path = url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
    path = QDir::cleanPath(path);
    if (path.isEmpty() || !QFileInfo(path).isDir() || m_folders.contains(path)) {
        return;
    }
    // A folder inside one already in the library adds nothing; one containing others replaces them
    for (const QString &folder : std::as_const(m_folders)) {
        if (path.startsWith(folder + QLatin1Char('/'))) {
            return;
        }
    }
    for (const QString &folder : QStringList(m_folders)) {
        if (folder.startsWith(path + QLatin1Char('/'))) {
            removeFolder(folder);
        }
    }
    m_folders << path;
    saveFolders();
    if (scan) {
        rescan();
    }
}

void Library::removeFolder(const QString &path)
{
    if (!m_folders.removeOne(path)) {
        return;
    }
    saveFolders();
    if (m_scanning) {
        m_stop = true;
        m_rescanAgain = true;
    }
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("DELETE FROM sounds WHERE root = ?"));
    q.addBindValue(path);
    q.exec();
    Q_EMIT indexChanged();
}

void Library::setStatus(const QString &status)
{
    if (status != m_scanStatus) {
        m_scanStatus = status;
        Q_EMIT scanStatusChanged();
    }
}

void Library::rescan()
{
    if (m_scanning) {
        m_rescanAgain = true;       // folders changed during a scan: scan again when it's done
        return;
    }
    m_stop = false;
    m_rescanAgain = false;
    m_scanning = true;
    Q_EMIT scanningChanged();
    const QStringList folders = m_folders;
    m_scan = QtConcurrent::run([this, folders] {
        scan(folders);
        QMetaObject::invokeMethod(this, [this] {
            m_scanning = false;
            Q_EMIT scanningChanged();
            Q_EMIT indexChanged();
            if (m_rescanAgain) {
                rescan();
            }
        }, Qt::QueuedConnection);
    });
}

void Library::stopScan()
{
    m_stop = true;
}

void Library::scanNow()
{
    scan(m_folders);
    Q_EMIT indexChanged();
}

void Library::scan(const QStringList &folders)
{
    const QString connection = QStringLiteral("scan-%1").arg(quintptr(QThread::currentThreadId()));
    {
        QSqlDatabase db = connectTo(m_databasePath, connection);
        // On a worker thread, tell the window through its event loop; scanNow() runs on the window's thread
        const bool worker = QThread::currentThread() != thread();
        auto status = [this, worker](const QString &text) {
            if (worker) QMetaObject::invokeMethod(this, [this, text] { setStatus(text); }, Qt::QueuedConnection);
            else setStatus(text);
        };
        auto refresh = [this, worker] {
            if (worker) QMetaObject::invokeMethod(this, &Library::indexChanged, Qt::QueuedConnection);
        };

        int added = 0, updated = 0, removed = 0, archives = 0, unreadable = 0;
        for (const QString &root : folders) {
            if (m_stop) break;
            if (!QFileInfo(root).isDir()) {
                status(QStringLiteral("%1 isn't available (a drive that isn't connected?)").arg(root));
                continue;       // keep its sounds: the drive may only be unplugged for now
            }
            status(QStringLiteral("Looking through %1…").arg(QDir(root).dirName()));

            // 1. What's there now: sound files, metadata CSVs, archives
            struct Found { qint64 size, mtime; };
            QHash<QString, Found> files;
            QHash<QString, qint64> csvs;
            QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot | QDir::Readable, QDirIterator::Subdirectories);
            while (it.hasNext() && !m_stop) {
                const QString path = it.next();
                const QFileInfo info = it.fileInfo();
                const QString name = info.fileName();
                if (name.startsWith(QLatin1Char('.'))) {
                    continue;   // macOS "._name" resource forks and other hidden files
                }
                if (isSoundFile(name)) {
                    files.insert(path, {info.size(), info.lastModified().toSecsSinceEpoch()});
                } else if (name.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
                    csvs.insert(path, info.lastModified().toSecsSinceEpoch());
                } else if (name.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)) {
                    ++archives;
                }
            }
            if (m_stop) break;

            // 2. What the index has
            QHash<QString, Found> known;
            QSqlQuery q(db);
            q.prepare(QStringLiteral("SELECT path, size, mtime FROM sounds WHERE root = ?"));
            q.addBindValue(root);
            q.exec();
            while (q.next()) {
                known.insert(q.value(0).toString(), {q.value(1).toLongLong(), q.value(2).toLongLong()});
            }

            // 3. The library's metadata CSVs: a new or changed one means its folder's files are read again
            struct CsvSet { QString dir; QHash<QString, CsvRecord> records; };
            QList<CsvSet> metadata;
            QStringList changedCsvDirs;
            QHash<QString, qint64> knownCsvs;
            q.exec(QStringLiteral("SELECT path, mtime FROM csvfiles"));
            while (q.next()) {
                knownCsvs.insert(q.value(0).toString(), q.value(1).toLongLong());
            }
            for (auto c = csvs.cbegin(); c != csvs.cend(); ++c) {
                auto records = readMetadataCsv(c.key());
                if (records.isEmpty()) {
                    continue;
                }
                const QString dir = QFileInfo(c.key()).absolutePath();
                metadata << CsvSet{dir, records};
                if (knownCsvs.value(c.key(), -1) != c.value()) {
                    changedCsvDirs << dir;
                    QSqlQuery save(db);
                    save.prepare(QStringLiteral("INSERT OR REPLACE INTO csvfiles(path, mtime) VALUES (?, ?)"));
                    save.addBindValue(c.key());
                    save.addBindValue(c.value());
                    save.exec();
                }
            }
            auto csvFor = [&](const QString &path) -> const CsvRecord * {
                const QString fileName = QFileInfo(path).fileName().toLower();
                const CsvRecord *best = nullptr;
                int bestLength = -1;
                for (const CsvSet &set : metadata) {
                    if (set.dir.size() > bestLength && path.startsWith(set.dir + QLatin1Char('/'))) {
                        auto r = set.records.constFind(fileName);
                        if (r != set.records.cend()) {
                            best = &r.value();
                            bestLength = set.dir.size();
                        }
                    }
                }
                return best;
            };

            // 4. Read new and changed files
            QStringList todo;
            for (auto f = files.cbegin(); f != files.cend(); ++f) {
                const auto k = known.constFind(f.key());
                bool csvChanged = false;
                for (const QString &dir : std::as_const(changedCsvDirs)) {
                    if (f.key().startsWith(dir + QLatin1Char('/'))) {
                        csvChanged = true;
                        break;
                    }
                }
                if (k == known.cend() || k->size != f->size || k->mtime != f->mtime || csvChanged) {
                    todo << f.key();
                }
            }
            std::sort(todo.begin(), todo.end());
            const QString insertSql = QStringLiteral(
                "INSERT INTO sounds(%1) VALUES (%2) ON CONFLICT(path) DO UPDATE SET "
                "root=excluded.root, folder=excluded.folder, name=excluded.name, format=excluded.format, "
                "size=excluded.size, mtime=excluded.mtime, duration=excluded.duration, rate=excluded.rate, "
                "bits=excluded.bits, channels=excluded.channels, title=excluded.title, artist=excluded.artist, "
                "album=excluded.album, genre=excluded.genre, comment=excluded.comment, description=excluded.description, "
                "category=excluded.category, subcategory=excluded.subcategory, catid=excluded.catid, "
                "library=excluded.library, keywords=excluded.keywords, musickey=excluded.musickey, bpm=excluded.bpm, "
                "tags=excluded.tags").arg(QString::fromLatin1(SOUND_COLUMNS), QStringList(25, QStringLiteral("?")).join(QLatin1Char(',')));
            QElapsedTimer sinceRefresh;
            sinceRefresh.start();
            db.transaction();
            for (int n = 0; n < todo.size() && !m_stop; ++n) {
                const QString &path = todo[n];
                SoundInfo info = readSound(path);
                if (info.durationMs == 0 && info.sampleRate == 0) {
                    ++unreadable;
                }
                const QString folder = QDir(root).relativeFilePath(QFileInfo(path).absolutePath());
                const QString relative = folder == QLatin1String(".") ? QString() : folder;
                if (const CsvRecord *record = csvFor(path)) {
                    applyCsvRecord(info, *record);
                }
                applyNameAndFolders(info, relative);
                QSqlQuery insert(db);
                insert.prepare(insertSql);
                const QVariantList values = {root, path, relative, info.name, info.format, info.size, info.modified,
                    info.durationMs, info.sampleRate, info.bitDepth, info.channels, info.title, info.artist, info.album,
                    info.genre, info.comment, info.description, info.category, info.subcategory, info.catId,
                    info.library, info.keywords, info.musicKey, info.bpm, searchTags(info)};
                for (const QVariant &v : values) {
                    insert.addBindValue(v);
                }
                if (!insert.exec()) {
                    qWarning("Library: %s: %s", qPrintable(path), qPrintable(insert.lastError().text()));
                }
                known.contains(path) ? ++updated : ++added;
                if (n % 50 == 0) {
                    status(QStringLiteral("Reading %1 of %2 new or changed sounds…").arg(n + 1).arg(todo.size()));
                }
                if (sinceRefresh.elapsed() > 3000) {        // let the list fill while a big first scan runs
                    db.commit();
                    refresh();
                    db.transaction();
                    sinceRefresh.restart();
                }
            }
            db.commit();
            if (m_stop) break;

            // 5. Files that are gone
            QSqlQuery remove(db);
            remove.prepare(QStringLiteral("DELETE FROM sounds WHERE path = ?"));
            db.transaction();
            for (auto k = known.cbegin(); k != known.cend(); ++k) {
                if (!files.contains(k.key())) {
                    remove.addBindValue(k.key());
                    remove.exec();
                    ++removed;
                }
            }
            db.commit();
        }

        // 6. Category names for CatIDs that only some files or CSVs spell out (AMBFarm -> AMBIENCE / FARM)
        QSqlQuery fillIn(db);
        fillIn.exec(QStringLiteral(
            "UPDATE sounds SET category = (SELECT k.category FROM sounds k WHERE k.catid = sounds.catid AND ifnull(k.category, '') <> '' LIMIT 1), "
            "subcategory = (SELECT k.subcategory FROM sounds k WHERE k.catid = sounds.catid AND ifnull(k.category, '') <> '' LIMIT 1) "
            "WHERE ifnull(category, '') = '' AND ifnull(catid, '') <> '' AND EXISTS (SELECT 1 FROM sounds k WHERE k.catid = sounds.catid AND ifnull(k.category, '') <> '')"));

        QStringList summary;
        if (m_stop) {
            summary << QStringLiteral("Scan stopped");
        } else {
            QSqlQuery count(db);
            count.exec(QStringLiteral("SELECT count(*) FROM sounds"));
            const int total = count.next() ? count.value(0).toInt() : 0;
            summary << QStringLiteral("%1 sounds").arg(total);
            if (added) summary << QStringLiteral("%1 new").arg(added);
            if (updated) summary << QStringLiteral("%1 updated").arg(updated);
            if (removed) summary << QStringLiteral("%1 removed").arg(removed);
            if (archives) summary << QStringLiteral("%1 zip archives not searched (unzip them to include their sounds)").arg(archives);
            if (unreadable) summary << QStringLiteral("%1 files couldn't be read").arg(unreadable);
        }
        status(summary.join(QStringLiteral(" · ")));
    }
    QSqlDatabase::removeDatabase(connection);
}
