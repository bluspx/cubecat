#pragma once

#include "CatEngine.h"

#include <QHash>
#include <QPixmap>
#include <QWidget>

class QScreen;

namespace LayerShellQt {
class Window;
}

/**
 * Frameless, transparent, 100% click-through floating overlay widget
 * rendering the animated Minecraft cat at its current global position.
 * Uses LayerShellQt on Wayland compositors (KDE Plasma Wayland, Hyprland, Sway, etc.)
 * and native window flags on X11, Windows, and macOS.
 */
class CatOverlayWindow : public QWidget {
    Q_OBJECT

public:
    explicit CatOverlayWindow(const CatEngine *engine, QWidget *parent = nullptr);

    void syncWithEngine();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void initLayerShellIfWayland();
    QScreen *screenForPoint(double gx, double gy) const;
    QPixmap spritePixmap(const QString &resourcePath);

    const CatEngine *m_engine;
    QHash<QString, QPixmap> m_pixmapCache;
    QString m_lastSpritePath;
    bool m_lastFacingLeft = true;
    double m_lastBounceY = 0.0;
    QString m_lastState;

    bool m_useLayerShell = false;
    LayerShellQt::Window *m_layerWindow = nullptr;
    QScreen *m_lastLayerScreen = nullptr;
    int m_lastMarginX = -99999;
    int m_lastMarginY = -99999;
};
