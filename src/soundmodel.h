// SPDX-License-Identifier: MIT
// The search results shown in the list: what's typed in the search field and the filters.
#pragma once

#include "library.h"

#include <QAbstractListModel>
#include <QTimer>

class SoundModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY queryChanged)
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY queryChanged)
    Q_PROPERTY(int channels READ channels WRITE setChannels NOTIFY queryChanged)
    Q_PROPERTY(int length READ length WRITE setLength NOTIFY queryChanged)
    Q_PROPERTY(QString within READ within WRITE setWithin NOTIFY queryChanged)
    Q_PROPERTY(int sort READ sort WRITE setSort NOTIFY queryChanged)
    Q_PROPERTY(bool filtered READ filtered NOTIFY queryChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1, PathRole, NameRole, LabelRole, FolderRole, CollectionRole, DescriptionRole, CategoryRole,
        DurationRole, DurationTextRole, FormatRole, FormatTextRole, ChannelsRole, KeyRole, BpmRole, FileUrlRole, HueRole,
    };

    explicit SoundModel(Library *library, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString text() const { return m_query.text; }
    void setText(const QString &text);
    QString format() const { return m_query.format; }
    void setFormat(const QString &format);
    int channels() const { return m_query.channels; }
    void setChannels(int channels);
    int length() const { return m_length; }       // 0 any, 1 under 1 s, 2 1-5 s, 3 5-30 s, 4 over 30 s
    void setLength(int length);
    QString within() const { return m_query.within; }
    void setWithin(const QString &folder);
    int sort() const { return int(m_query.sort); }
    void setSort(int sort);
    bool filtered() const;
    int count() const { return int(m_rows.size()); }

    Q_INVOKABLE QVariantMap details(int row) const;     // everything known about one sound, for the details view
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    Q_INVOKABLE void clearFilters();

    static QString durationText(qint64 ms);
    // A colour for a category or collection name: one of twelve hues (0-1) that look good on light and dark
    static qreal hueFor(const QString &name);
    // What a sound's colour follows: its category, else its CatID's category part, else its pack
    static QString colourKey(const SoundRow &row);
    static QString formatText(const SoundInfo &info);

Q_SIGNALS:
    void queryChanged();
    void countChanged();
    void reloaded();

private:
    void scheduleReload(int delay = 120);
    void reload();
    Library *m_library;
    SoundQuery m_query;
    int m_length = 0;
    QList<SoundRow> m_rows;
    QTimer m_reloadTimer;
};
