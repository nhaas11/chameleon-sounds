// SPDX-License-Identifier: MIT
#include "app.h"
#include "soundmodel.h"

#include <KIO/OpenFileManagerWindowJob>

#include <QClipboard>
#include <QDesktopServices>
#include <QDrag>
#include <QGuiApplication>
#include <QIcon>
#include <QMimeData>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QUrl>

App::App(QObject *parent)
    : QObject(parent)
{
    QSettings settings;
    m_autoplay = settings.value(QStringLiteral("window/autoplay"), true).toBool();
    m_showSidebar = settings.value(QStringLiteral("window/sidebar"), true).toBool();
}

QString App::version() const
{
    return QCoreApplication::applicationVersion();
}

void App::setAutoplay(bool on)
{
    if (on != m_autoplay) {
        m_autoplay = on;
        QSettings().setValue(QStringLiteral("window/autoplay"), on);
        Q_EMIT autoplayChanged();
    }
}

void App::setShowSidebar(bool on)
{
    if (on != m_showSidebar) {
        m_showSidebar = on;
        QSettings().setValue(QStringLiteral("window/sidebar"), on);
        Q_EMIT showSidebarChanged();
    }
}

qreal App::hueFor(const QString &name) const
{
    return SoundModel::hueFor(name);
}

void App::showInFolder(const QString &path)
{
    KIO::highlightInFileManager({QUrl::fromLocalFile(path)});
}

void App::openWithDefaultApp(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void App::copyFile(const QString &path)
{
    auto *data = new QMimeData;
    data->setUrls({QUrl::fromLocalFile(path)});
    data->setText(path);
    QGuiApplication::clipboard()->setMimeData(data);
}

void App::startDrag(const QString &path, QObject *source)
{
    auto *item = qobject_cast<QQuickItem *>(source);
    QObject *owner = item && item->window() ? static_cast<QObject *>(item->window()) : static_cast<QObject *>(this);
    auto *drag = new QDrag(owner);
    auto *data = new QMimeData;
    data->setUrls({QUrl::fromLocalFile(path)});
    drag->setMimeData(data);
    drag->setPixmap(QIcon::fromTheme(QStringLiteral("audio-x-generic")).pixmap(48, 48));
    drag->exec(Qt::CopyAction);
}
