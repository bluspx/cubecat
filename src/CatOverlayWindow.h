#pragma once

#include "CatEngine.h"

#include <QHash>
#include <QPixmap>
#include <QWidget>

/**
 * Frameless, transparent, 100% click-through floating overlay widget
 * rendering the animated Minecraft cat at its current global position.
 */
class CatOverlayWindow : public QWidget {
    Q_OBJECT

public:
    explicit CatOverlayWindow(const CatEngine *engine, QWidget *parent = nullptr);

    void syncWithEngine();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QPixmap spritePixmap(const QString &resourcePath);

    const CatEngine *m_engine;
    QHash<QString, QPixmap> m_pixmapCache;
    QString m_lastSpritePath;
    bool m_lastFacingLeft = true;
    double m_lastBounceY = 0.0;
    QString m_lastState;
};
