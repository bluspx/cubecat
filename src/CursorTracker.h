#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QTimer>

#include <memory>

class QTemporaryFile;

/**
 * Cross-platform global cursor tracker.
 * - Linux Hyprland: queries Hyprland's UNIX IPC socket (~125Hz active / 40Hz idle)
 * - Linux KDE Plasma Wayland: injects a throttled KWin script pushing cursorPos over D-Bus
 * - Windows / macOS / Linux X11: polls QCursor::pos()
 */
class CursorTracker : public QObject {
    Q_OBJECT
#ifdef Q_OS_LINUX
    Q_CLASSINFO("D-Bus Interface", "dev.bluspx.cubecat.Cursor")
#endif

public:
    explicit CursorTracker(QObject *parent = nullptr);
    ~CursorTracker() override;

    void start();
    QPointF pollNow(bool *ok = nullptr);

#ifdef Q_OS_LINUX
public slots:
    Q_SCRIPTABLE void Update(double x, double y);
#endif

signals:
    void cursorMoved(double x, double y);

private slots:
    void onPollTick();

private:
    static QString findHyprlandSocket();
    bool queryHyprlandCursor(QPointF &outPos);
    bool startKWinBridge();
    void stopKWinBridge();

    QString m_hyprSocketPath;
    bool m_kwinActive = false;
    int m_kwinScriptId = -1;
    std::unique_ptr<QTemporaryFile> m_kwinScriptFile;

    QTimer m_pollTimer;
    QElapsedTimer m_idleClock;
    QPointF m_lastPos;
    bool m_hasLast = false;
    bool m_activeRate = true;
};
