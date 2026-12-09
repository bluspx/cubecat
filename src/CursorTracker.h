#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QTimer>

/**
 * Cross-platform global cursor tracker.
 * Uses Hyprland's UNIX IPC socket when running under Hyprland, and QCursor::pos()
 * elsewhere (Windows, macOS, X11, etc.).
 */
class CursorTracker : public QObject {
    Q_OBJECT

public:
    explicit CursorTracker(QObject *parent = nullptr);

    void start();
    QPointF pollNow(bool *ok = nullptr);

signals:
    void cursorMoved(double x, double y);

private slots:
    void onPollTick();

private:
    static QString findHyprlandSocket();
    bool queryHyprlandCursor(QPointF &outPos);

    QString m_hyprSocketPath;
    QTimer m_pollTimer;
    QElapsedTimer m_idleClock;
    QPointF m_lastPos;
    bool m_hasLast = false;
    bool m_activeRate = true;
};
