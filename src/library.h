// SPDX-License-Identifier: MIT
// The sound library: the folders to search, an SQLite index with full-text search over every file's
// metadata, and a background scan that keeps it up to date (only changed files are read again).
#pragma once

#include "metadata.h"

#include <QFuture>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include <atomic>

struct SoundRow {
    qint64 id = 0;
    QString root;           // the library folder it was found in
    QString folder;         // its folder, relative to root
    SoundInfo info;
};

struct SoundQuery {
    QString text;           // words to find; -word leaves out sounds with that word
    QString format;         // "" = any, else wav, flac, mp3...
    int channels = 0;       // 0 = any, 1 = mono, 2 = stereo, 3 = more than two
    double minSeconds = 0;  // 0 = no limit
    double maxSeconds = 0;
    QString within;         // only sounds under this folder (absolute path); "" = everywhere
    enum Sort { Best, Name, Shortest, Longest, Newest };
    Sort sort = Best;
};

class Library : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QString scanStatus READ scanStatus NOTIFY scanStatusChanged)
    Q_PROPERTY(int soundCount READ soundCount NOTIFY indexChanged)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY indexChanged)
    Q_PROPERTY(QStringList formats READ formats NOTIFY indexChanged)

public:
    // databasePath empty: ~/.local/share/chameleon-sounds/library.db
    explicit Library(const QString &databasePath = QString(), QObject *parent = nullptr);
    ~Library() override;

    QStringList folders() const { return m_folders; }
    bool scanning() const { return m_scanning; }
    QString scanStatus() const { return m_scanStatus; }
    int soundCount() const;
    QVariantList collections() const;     // [{path, label, depth, count}]: library folders and their packs
    QStringList formats() const;

    Q_INVOKABLE void addFolder(const QString &pathOrUrl, bool scan = true);
    Q_INVOKABLE void removeFolder(const QString &path);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void stopScan();

    QList<SoundRow> search(const SoundQuery &query) const;
    SoundRow sound(qint64 id) const;

    // For tests: the full-text expression for what was typed
    static QString ftsExpression(const QString &text);
    // Scans now, on this thread (for tests and the command line)
    void scanNow();
    void setFolders(const QStringList &folders);     // without saving to the settings (tests)

Q_SIGNALS:
    void foldersChanged();
    void scanningChanged();
    void scanStatusChanged();
    void indexChanged();

private:
    void openDatabase();
    void saveFolders();
    void scan(const QStringList &folders);      // runs on a worker thread
    void setStatus(const QString &status);
    QString m_databasePath;
    QString m_connection;
    QStringList m_folders;
    bool m_scanning = false;
    bool m_rescanAgain = false;
    QString m_scanStatus;
    QFuture<void> m_scan;
    std::atomic<bool> m_stop{false};
};
