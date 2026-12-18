// SPDX-License-Identifier: MIT
// Chameleon Sounds: find sounds in your library by their metadata, hear them, drag them into your project.
//   chameleon-sounds                    the window
//   chameleon-sounds --add-folder DIR   adds a library folder first
//   chameleon-sounds --scan             updates the index without a window, prints a summary
#include "app.h"
#include "library.h"
#include "mpris.h"
#include "player.h"
#include "soundmodel.h"
#include "waveform.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>

int main(int argc, char **argv)
{
    // Plasma's own look for the controls, unless the user chose another style
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Chameleon Sounds"));
    app.setApplicationVersion(QStringLiteral(CHAMELEON_SOUNDS_VERSION));
    app.setOrganizationName(QStringLiteral("Gumshoe.Tech"));
    app.setDesktopFileName(QStringLiteral("chameleon-sounds"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("chameleon-sounds"), QIcon::fromTheme(QStringLiteral("audio-x-generic"))));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Find sounds in your library by their metadata."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption addOption(QStringLiteral("add-folder"), QStringLiteral("Add a folder to the library."),
                                       QStringLiteral("folder"));
    const QCommandLineOption scanOption(QStringLiteral("scan"), QStringLiteral("Update the index and quit."));
    parser.addOption(addOption);
    parser.addOption(scanOption);
    parser.process(app);

    Library library;
    if (parser.isSet(addOption)) {
        for (const QString &folder : parser.values(addOption)) {
            library.addFolder(folder, false);
        }
    }
    if (parser.isSet(scanOption)) {
        QTextStream out(stdout);
        QObject::connect(&library, &Library::scanStatusChanged, [&] { out << library.scanStatus() << '\n'; out.flush(); });
        library.scanNow();
        QCoreApplication::processEvents();
        out << library.scanStatus() << '\n';
        return 0;
    }

    // For automated tests: quit normally after a delay
    const int quitAfter = qEnvironmentVariableIntValue("CHAMELEON_SOUNDS_QUIT_AFTER");
    if (quitAfter > 0) {
        QTimer::singleShot(quitAfter, &app, &QApplication::quit);
    }

    App settings;
    Player player;
    SoundModel sounds(&library);
    startMpris(&player);

    qmlRegisterSingletonInstance("Sounds", 1, 0, "App", &settings);
    qmlRegisterSingletonInstance("Sounds", 1, 0, "Library", &library);
    qmlRegisterSingletonInstance("Sounds", 1, 0, "Sounds", &sounds);
    qmlRegisterSingletonInstance("Sounds", 1, 0, "Player", &player);
    qmlRegisterType<WaveformItem>("Sounds", 1, 0, "Waveform");

    // For automated tests: start with a search
    const QString search = qEnvironmentVariable("CHAMELEON_SOUNDS_SEARCH");
    if (!search.isEmpty()) {
        sounds.setText(search);
    }

    QQmlApplicationEngine engine;
    engine.loadFromModule("tech.gumshoe.sounds", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    QTimer::singleShot(500, &library, &Library::rescan);

    // For automated tests: save a screenshot of the window and quit
    const QString shot = qEnvironmentVariable("CHAMELEON_SOUNDS_SCREENSHOT");
    if (!shot.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        // Select a row and show it in the player bar (without playing it)
        if (qEnvironmentVariableIsSet("CHAMELEON_SOUNDS_SELECT")) {
            const int row = qEnvironmentVariableIntValue("CHAMELEON_SOUNDS_SELECT");
            QTimer::singleShot(1500, window, [window, &sounds, &player, row] {
                QMetaObject::invokeMethod(window, "select", Q_ARG(QVariant, row), Q_ARG(QVariant, false));
                const QVariantMap sound = sounds.details(row);
                window->setProperty("playingHue", sound.value(QStringLiteral("hue")));
                player.cue(sound.value(QStringLiteral("path")).toString(), sound.value(QStringLiteral("name")).toString(),
                           sound.value(QStringLiteral("collection")).toString());
            });
        }
        QTimer::singleShot(qMax(1000, qEnvironmentVariableIntValue("CHAMELEON_SOUNDS_SHOT_DELAY")), &app, [window, shot] {
            window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }     // after the window is up: pick up changes since last time
    return app.exec();
}
