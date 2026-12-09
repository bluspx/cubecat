#include "CursorTracker.h"

#include <QCursor>
#include <QDir>
#include <QFileInfo>
#include <QLocalSocket>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

CursorTracker::CursorTracker(QObject *parent)
    : QObject(parent) {
#ifdef Q_OS_LINUX
    m_hyprSocketPath = findHyprlandSocket();
#endif
    connect(&m_pollTimer, &QTimer::timeout, this, &CursorTracker::onPollTick);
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

QPointF CursorTracker::pollNow(bool *ok) {
    QPointF pos;
    if (!m_hyprSocketPath.isEmpty() && queryHyprlandCursor(pos)) {
        if (ok) {
            *ok = true;
        }
        return pos;
    }
    pos = QCursor::pos();
    if (ok) {
        *ok = true;
    }
    return pos;
}

void CursorTracker::start() {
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
