// SPDX-License-Identifier: MIT
// Settings and file actions for the window: play on select, showing a file in Dolphin, copying it.
#pragma once

#include <QObject>
#include <QStringList>

class App : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool autoplay READ autoplay WRITE setAutoplay NOTIFY autoplayChanged)
    Q_PROPERTY(bool showSidebar READ showSidebar WRITE setShowSidebar NOTIFY showSidebarChanged)
    Q_PROPERTY(QString version READ version CONSTANT)

public:
    explicit App(QObject *parent = nullptr);

    bool autoplay() const { return m_autoplay; }
    void setAutoplay(bool on);
    bool showSidebar() const { return m_showSidebar; }
    void setShowSidebar(bool on);
    QString version() const;

    Q_INVOKABLE qreal hueFor(const QString &name) const;
    Q_INVOKABLE void showInFolder(const QString &path);
    Q_INVOKABLE void openWithDefaultApp(const QString &path);
    // Copies the file itself (paste it in Dolphin or a video editor) and its path as text
    Q_INVOKABLE void copyFile(const QString &path);
    // Starts dragging the file out of the window, to a video editor, a DAW or a folder
    Q_INVOKABLE void startDrag(const QString &path, QObject *source);

Q_SIGNALS:
    void autoplayChanged();
    void showSidebarChanged();

private:
    bool m_autoplay = true;
    bool m_showSidebar = true;
};
