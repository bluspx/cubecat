#include "CatEngine.h"
#include "CatOverlayWindow.h"
#include "CursorTracker.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QPixmap>
#include <QSocketNotifier>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

#ifdef Q_OS_UNIX
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

static int g_sigFd[2] = {-1, -1};
static void unixSignalHandler(int) {
    const char b = 1;
    if (g_sigFd[1] >= 0) {
        const ssize_t unused = ::write(g_sigFd[1], &b, sizeof(b));
        (void)unused;
    }
}
#endif

namespace {

int runSelfTest() {
    QTemporaryDir tempConfig;
    if (!tempConfig.isValid()) {
        std::fprintf(stderr, "Self-test failed: unable to create temp config dir\n");
        return 1;
    }
    qputenv("XDG_CONFIG_HOME", tempConfig.path().toUtf8());

    // Verify all 11 skins and all 24 frames load cleanly from embedded resources
    static const char *kFrameNames[] = {
        "idle_0", "idle_1", "idle_2", "idle_3", "blink", "alert",
        "walk_0", "walk_1", "walk_2", "walk_3", "walk_4", "walk_5", "walk_6", "walk_7",
        "sit_0", "sit_1", "sit_2", "sit_3", "sit_blink", "sit_groom_0", "sit_groom_1",
        "sleep_0", "sleep_1", "point",
    };

    for (const QString &skin : CatEngine::availableSkins()) {
        for (const char *frame : kFrameNames) {
            const QString res = QStringLiteral(":/assets/mc_skins/rendered/%1/mc_%2@3x.png")
                                    .arg(skin, QLatin1String(frame));
            QPixmap pm(res);
            if (pm.isNull()) {
                std::fprintf(stderr, "Self-test failed: missing resource %s\n", qPrintable(res));
                return 1;
            }
        }
    }

    CatEngine engine;
    if (engine.currentSkin() != QLatin1String("jellie")) {
        std::fprintf(stderr, "Self-test failed: expected default skin 'jellie'\n");
        return 1;
    }

    if (!engine.saveSkin(QStringLiteral("calico"))) {
        std::fprintf(stderr, "Self-test failed: could not save skin\n");
        return 1;
    }
    if (engine.loadSavedSkin() != QLatin1String("calico")) {
        std::fprintf(stderr, "Self-test failed: could not reload saved skin\n");
        return 1;
    }
    engine.setSkin(QStringLiteral("calico"));

    // Simulate cursor spawn + chase + settle + sit + sleep
    engine.initCursor(500.0, 400.0);
    if (!engine.isInitialized()) {
        std::fprintf(stderr, "Self-test failed: engine not initialized\n");
        return 1;
    }

    engine.updateCursor(950.0, 620.0);
    if (engine.behaviorState() != QLatin1String("chasing")) {
        std::fprintf(stderr, "Self-test failed: expected chasing state, got %s\n",
                     qPrintable(engine.behaviorState()));
        return 1;
    }

    for (int i = 0; i < 300; ++i) {
        engine.step(0.016);
    }
    if (!engine.isIdleState()) {
        std::fprintf(stderr, "Self-test failed: cat did not settle into idle state (%s)\n",
                     qPrintable(engine.behaviorState()));
        return 1;
    }

    // Advance 13 seconds of simulated idle time -> should reach idle_sleep
    for (int i = 0; i < 260; ++i) {
        engine.step(0.05);
    }
    if (engine.behaviorState() != QLatin1String("idle_sleep")) {
        std::fprintf(stderr, "Self-test failed: expected idle_sleep, got %s\n",
                     qPrintable(engine.behaviorState()));
        return 1;
    }

    std::printf("CubeCat self-test PASSED (%lld skins, 24 frames/skin verified)\n",
                static_cast<long long>(CatEngine::availableSkins().size()));
    return 0;
}

#ifdef Q_OS_UNIX
QString ipcSocketPath() {
    const QString runtimeDir = qEnvironmentVariable(
        "XDG_RUNTIME_DIR",
        QStringLiteral("/run/user/%1").arg(static_cast<qulonglong>(::getuid()))
    );
    return QDir(runtimeDir).filePath(QStringLiteral("minecraft-cat.sock"));
}
#endif

} // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("cubecat"));
    app.setOrganizationName(QStringLiteral("minecraft-cat"));
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("CubeCat — 3D Minecraft Cat Cursor Companion"));
    parser.addHelpOption();
    QCommandLineOption skinOpt(
        QStringLiteral("skin"),
        QStringLiteral("Start with a specific skin name (and remember it)."),
        QStringLiteral("name")
    );
    QCommandLineOption selfTestOpt(
        QStringLiteral("self-test"),
        QStringLiteral("Run headless physics and embedded resource verification, then exit.")
    );
    parser.addOption(skinOpt);
    parser.addOption(selfTestOpt);
    parser.process(app);

    if (parser.isSet(selfTestOpt)) {
        return runSelfTest();
    }

    CatEngine engine;
    if (parser.isSet(skinOpt)) {
        const QString requested = parser.value(skinOpt).trimmed().toLower();
        if (CatEngine::isValidSkin(requested)) {
            engine.setSkin(requested);
            engine.saveSkin(requested);
        } else {
            std::fprintf(stderr, "Unknown skin '%s'. Available: %s\n",
                         qPrintable(requested),
                         qPrintable(CatEngine::availableSkins().join(QStringLiteral(", "))));
            return 1;
        }
    }

    CatOverlayWindow overlay(&engine);
    CursorTracker tracker;

    QObject::connect(&tracker, &CursorTracker::cursorMoved, &app, [&](double x, double y) {
        engine.updateCursor(x, y);
        overlay.syncWithEngine();
    });

    // Adaptive physics/animation loop (high-rate while chasing, low-rate while resting)
    QElapsedTimer frameClock;
    frameClock.start();
    QTimer tickTimer;
    auto updateTickRate = [&]() {
        const int targetMs = engine.needsHighRefresh()
            ? 8
            : (engine.showSleepZ() ? 33 : 100);
        if (tickTimer.interval() != targetMs) {
            tickTimer.setInterval(targetMs);
        }
    };

    QObject::connect(&tickTimer, &QTimer::timeout, &app, [&]() {
        const double dt = static_cast<double>(frameClock.restart()) / 1000.0;
        engine.step(dt);
        overlay.syncWithEngine();
        updateTickRate();
    });

    // System tray menu for cross-platform skin switching (Windows / macOS / Linux DEs)
    QSystemTrayIcon *tray = nullptr;
    QList<QAction *> skinActions;
    auto syncTrayUi = [&]() {
        if (!tray) {
            return;
        }
        tray->setIcon(QIcon(QStringLiteral(":/assets/mc_skins/rendered/%1/mc_idle_0@3x.png")
                                .arg(engine.currentSkin())));
        for (QAction *act : skinActions) {
            act->setChecked(act->data().toString() == engine.currentSkin());
        }
    };

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        tray = new QSystemTrayIcon(&app);
        auto *trayMenu = new QMenu();
        auto *skinMenu = trayMenu->addMenu(QStringLiteral("Cat Skin"));
        auto *skinGroup = new QActionGroup(skinMenu);
        skinGroup->setExclusive(true);

        for (const QString &skinName : CatEngine::availableSkins()) {
            auto *act = skinMenu->addAction(skinName);
            act->setCheckable(true);
            act->setData(skinName);
            skinGroup->addAction(act);
            skinActions.append(act);
            QObject::connect(act, &QAction::triggered, &app, [&, skinName]() {
                engine.setSkin(skinName);
                engine.saveSkin(skinName);
                syncTrayUi();
                overlay.syncWithEngine();
            });
        }

        auto *pauseAction = trayMenu->addAction(QStringLiteral("Sleep / Pause"));
        pauseAction->setCheckable(true);
        QObject::connect(pauseAction, &QAction::toggled, &app, [&](bool checked) {
            engine.setPaused(checked);
            overlay.syncWithEngine();
            updateTickRate();
        });

        trayMenu->addSeparator();
        auto *quitAction = trayMenu->addAction(QStringLiteral("Quit CubeCat"));
        QObject::connect(quitAction, &QAction::triggered, &app, &QCoreApplication::quit);

        tray->setContextMenu(trayMenu);
        tray->setToolTip(QStringLiteral("CubeCat — Minecraft Cat Companion"));
        syncTrayUi();
        tray->show();
    }

#ifdef Q_OS_UNIX
    // Expose compatible IPC socket so bin/minecraft-cat-ctl works on Linux/macOS too
    const QString sockPath = ipcSocketPath();
    if (QFileInfo::exists(sockPath)) {
        QFile::remove(sockPath);
    }
    QLocalServer ipcServer;
    if (ipcServer.listen(sockPath)) {
        QFile::setPermissions(sockPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QObject::connect(&ipcServer, &QLocalServer::newConnection, &app, [&]() {
            while (QLocalSocket *client = ipcServer.nextPendingConnection()) {
                QObject::connect(client, &QLocalSocket::readyRead, client, [&, client]() {
                    const QByteArray raw = client->readAll();
                    const QJsonDocument doc = QJsonDocument::fromJson(raw);
                    QJsonObject res;
                    if (!doc.isObject()) {
                        res.insert(QStringLiteral("status"), QStringLiteral("error"));
                        res.insert(QStringLiteral("error"), QStringLiteral("Invalid JSON"));
                    } else {
                        const QJsonObject req = doc.object();
                        const QString cmd = req.value(QStringLiteral("cmd")).toString().trimmed().toLower();
                        if (cmd == QLatin1String("skin")) {
                            const QString name = req.value(QStringLiteral("name")).toString().trimmed().toLower();
                            if (CatEngine::isValidSkin(name)) {
                                engine.setSkin(name);
                                engine.saveSkin(name);
                                syncTrayUi();
                                overlay.syncWithEngine();
                                res.insert(QStringLiteral("status"), QStringLiteral("ok"));
                                res.insert(QStringLiteral("skin"), name);
                            } else {
                                res.insert(QStringLiteral("status"), QStringLiteral("error"));
                                res.insert(QStringLiteral("error"),
                                           QStringLiteral("Unknown skin '%1'").arg(name));
                            }
                        } else if (cmd == QLatin1String("skins")) {
                            res.insert(QStringLiteral("status"), QStringLiteral("ok"));
                            res.insert(QStringLiteral("current"), engine.currentSkin());
                        } else if (cmd == QLatin1String("ping")) {
                            res.insert(QStringLiteral("status"), QStringLiteral("pong"));
                            res.insert(QStringLiteral("skin"), engine.currentSkin());
                        } else {
                            res.insert(QStringLiteral("status"), QStringLiteral("error"));
                            res.insert(QStringLiteral("error"), QStringLiteral("Unknown command: %1").arg(cmd));
                        }
                    }
                    client->write(QJsonDocument(res).toJson(QJsonDocument::Compact));
                    client->flush();
                    client->disconnectFromServer();
                });
                QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            }
        });
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&]() {
        ipcServer.close();
        if (QFileInfo::exists(sockPath)) {
            QFile::remove(sockPath);
        }
    });

    if (::pipe(g_sigFd) == 0) {
        ::fcntl(g_sigFd[0], F_SETFL, O_NONBLOCK);
        ::fcntl(g_sigFd[1], F_SETFL, O_NONBLOCK);
        auto *sigNotifier = new QSocketNotifier(g_sigFd[0], QSocketNotifier::Read, &app);
        QObject::connect(sigNotifier, &QSocketNotifier::activated, &app, [&]() {
            char buf[16];
            while (::read(g_sigFd[0], buf, sizeof(buf)) > 0) {}
            QCoreApplication::quit();
        });
        std::signal(SIGINT, unixSignalHandler);
        std::signal(SIGTERM, unixSignalHandler);
    }
#endif

    bool ok = false;
    const QPointF initialPos = tracker.pollNow(&ok);
    if (ok) {
        engine.initCursor(initialPos.x(), initialPos.y());
        overlay.syncWithEngine();
    }

    tracker.start();
    updateTickRate();
    tickTimer.start();

    return app.exec();
}
