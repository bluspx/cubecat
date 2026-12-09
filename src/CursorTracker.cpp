#include "CursorTracker.h"

#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QTemporaryFile>

#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <unistd.h>
#endif

CursorTracker::CursorTracker(QObject *parent)
    : QObject(parent) {
#ifdef Q_OS_LINUX
    m_hyprSocketPath = findHyprlandSocket();
#endif
    connect(&m_pollTimer, &QTimer::timeout, this, &CursorTracker::onPollTick);
}

CursorTracker::~CursorTracker() {
    stopKWinBridge();
}

QString CursorTracker::findHyprlandSocket() {
#ifdef Q_OS_LINUX
    const QString runtimeDir = qEnvironmentVariable(
        "XDG_RUNTIME_DIR",
        QStringLiteral("/run/user/%1").arg(static_cast<qulonglong>(::getuid()))
    );
    const QString sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (!sig.isEmpty()) {
        const QString candidate = QDir(runtimeDir).filePath(QStringLiteral("hypr/%1/.socket.sock").arg(sig));
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    const QDir hyprBase(QDir(runtimeDir).filePath(QStringLiteral("hypr")));
    if (hyprBase.exists()) {
        const QStringList entries = hyprBase.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &entry : entries) {
            const QString candidate = hyprBase.filePath(entry + QStringLiteral("/.socket.sock"));
            if (QFileInfo::exists(candidate)) {
                return candidate;
            }
        }
    }
#endif
    return {};
}

bool CursorTracker::queryHyprlandCursor(QPointF &outPos) {
#ifdef Q_OS_LINUX
    if (m_hyprSocketPath.isEmpty() || !QFileInfo::exists(m_hyprSocketPath)) {
        m_hyprSocketPath = findHyprlandSocket();
        if (m_hyprSocketPath.isEmpty()) {
            return false;
        }
    }

    QLocalSocket sock;
    sock.connectToServer(m_hyprSocketPath, QIODevice::ReadWrite);
    if (!sock.waitForConnected(25)) {
        return false;
    }
    sock.write("cursorpos");
    sock.flush();
    if (!sock.waitForReadyRead(25)) {
        return false;
    }
    const QByteArray raw = sock.readAll().trimmed();
    const QList<QByteArray> parts = raw.split(',');
    if (parts.size() != 2) {
        return false;
    }
    bool okX = false;
    bool okY = false;
    const double x = parts[0].trimmed().toDouble(&okX);
    const double y = parts[1].trimmed().toDouble(&okY);
    if (!okX || !okY) {
        return false;
    }
    outPos = QPointF(x, y);
    return true;
#else
    Q_UNUSED(outPos);
    return false;
#endif
}

bool CursorTracker::startKWinBridge() {
#ifdef Q_OS_LINUX
    if (!QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
        return false;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()
        || !bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin"))) {
        return false;
    }

    bus.registerService(QStringLiteral("dev.bluspx.cubecat"));
    if (!bus.registerObject(QStringLiteral("/Cursor"), this, QDBusConnection::ExportScriptableSlots)) {
        return false;
    }

    QDBusInterface scripting(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        bus
    );
    if (!scripting.isValid()) {
        return false;
    }

    // Clean up any leftover script from an earlier run
    scripting.call(QStringLiteral("unloadScript"), QStringLiteral("cubecat-cursor"));

    m_kwinScriptFile = std::make_unique<QTemporaryFile>(QDir::tempPath() + QStringLiteral("/cubecat-kwin-XXXXXX.js"));
    if (!m_kwinScriptFile->open()) {
        m_kwinScriptFile.reset();
        return false;
    }

    const QByteArray js = QByteArrayLiteral(
        "var lastSent = 0;\n"
        "function sendCursor() {\n"
        "  var now = Date.now();\n"
        "  if (now - lastSent < 8) return;\n"
        "  lastSent = now;\n"
        "  var p = workspace.cursorPos;\n"
        "  callDBus('dev.bluspx.cubecat', '/Cursor', 'dev.bluspx.cubecat.Cursor', 'Update', p.x, p.y);\n"
        "}\n"
        "if (workspace && workspace.cursorPosChanged) {\n"
        "  workspace.cursorPosChanged.connect(sendCursor);\n"
        "}\n"
        "sendCursor();\n"
    );
    m_kwinScriptFile->write(js);
    m_kwinScriptFile->flush();

    QDBusReply<int> reply = scripting.call(
        QStringLiteral("loadScript"),
        m_kwinScriptFile->fileName(),
        QStringLiteral("cubecat-cursor")
    );
    if (!reply.isValid() || reply.value() < 0) {
        m_kwinScriptFile.reset();
        return false;
    }

    m_kwinScriptId = reply.value();
    // KWin 6 uses /Scripting/Script<id>, KWin 5 used /<id>
    QDBusInterface script6(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Scripting/Script%1").arg(m_kwinScriptId),
        QStringLiteral("org.kde.kwin.Script"),
        bus
    );
    if (script6.isValid()) {
        script6.call(QStringLiteral("run"));
    } else {
        QDBusInterface script5(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/%1").arg(m_kwinScriptId),
            QStringLiteral("org.kde.kwin.Script"),
            bus
        );
        if (script5.isValid()) {
            script5.call(QStringLiteral("run"));
        }
    }
    scripting.call(QStringLiteral("start"));

    m_kwinActive = true;
    return true;
#else
    return false;
#endif
}

void CursorTracker::stopKWinBridge() {
#ifdef Q_OS_LINUX
    if (!m_kwinActive) {
        return;
    }
    m_kwinActive = false;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        if (m_kwinScriptId >= 0) {
            QDBusInterface script6(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/Scripting/Script%1").arg(m_kwinScriptId),
                QStringLiteral("org.kde.kwin.Script"),
                bus
            );
            if (script6.isValid()) {
                script6.call(QStringLiteral("stop"));
            }
        }
        QDBusInterface scripting(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting"),
            QStringLiteral("org.kde.kwin.Scripting"),
            bus
        );
        if (scripting.isValid()) {
            scripting.call(QStringLiteral("unloadScript"), QStringLiteral("cubecat-cursor"));
        }
        bus.unregisterObject(QStringLiteral("/Cursor"));
        bus.unregisterService(QStringLiteral("dev.bluspx.cubecat"));
    }
    m_kwinScriptId = -1;
    m_kwinScriptFile.reset();
#endif
}

#ifdef Q_OS_LINUX
void CursorTracker::Update(double x, double y) {
    const QPointF pos(x, y);
    if (!m_hasLast || pos != m_lastPos) {
        m_lastPos = pos;
        m_hasLast = true;
        emit cursorMoved(x, y);
    }
}
#endif

QPointF CursorTracker::pollNow(bool *ok) {
    QPointF pos;
    if (!m_hyprSocketPath.isEmpty() && queryHyprlandCursor(pos)) {
        if (ok) {
            *ok = true;
        }
        return pos;
    }
    if (m_kwinActive && m_hasLast) {
        if (ok) {
            *ok = true;
        }
        return m_lastPos;
    }
    pos = QCursor::pos();
    if (ok) {
        *ok = true;
    }
    return pos;
}

void CursorTracker::start() {
    if (m_hyprSocketPath.isEmpty() && startKWinBridge()) {
        return;
    }
    m_idleClock.start();
    m_activeRate = true;
    m_pollTimer.start(8);
    onPollTick();
}

void CursorTracker::onPollTick() {
    bool ok = false;
    const QPointF pos = pollNow(&ok);
    if (!ok) {
        return;
    }

    if (!m_hasLast || pos != m_lastPos) {
        m_lastPos = pos;
        m_hasLast = true;
        m_idleClock.restart();
        if (!m_activeRate) {
            m_activeRate = true;
            m_pollTimer.setInterval(8);
        }
        emit cursorMoved(pos.x(), pos.y());
        return;
    }

    if (m_activeRate && m_idleClock.elapsed() > 250) {
        m_activeRate = false;
        m_pollTimer.setInterval(25);
    }
}
