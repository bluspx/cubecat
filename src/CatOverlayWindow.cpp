#include "CatOverlayWindow.h"

#include <QFont>
#include <QPainter>
#include <QPaintEvent>

#include <cmath>

CatOverlayWindow::CatOverlayWindow(const CatEngine *engine, QWidget *parent)
    : QWidget(parent), m_engine(engine) {
    setWindowFlags(
        Qt::FramelessWindowHint
        | Qt::WindowStaysOnTopHint
        | Qt::Tool
        | Qt::WindowTransparentForInput
        | Qt::WindowDoesNotAcceptFocus
    );
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_NoSystemBackground, true);

    setFixedSize(CatEngine::kSpriteWidth, CatEngine::kSpriteHeight);
}

QPixmap CatOverlayWindow::spritePixmap(const QString &resourcePath) {
    auto it = m_pixmapCache.constFind(resourcePath);
    if (it != m_pixmapCache.constEnd()) {
        return it.value();
    }
    QPixmap pm(resourcePath);
    m_pixmapCache.insert(resourcePath, pm);
    return pm;
}

void CatOverlayWindow::syncWithEngine() {
    if (!m_engine || !m_engine->isInitialized()) {
        if (isVisible()) {
            hide();
        }
        return;
    }

    const int targetX = static_cast<int>(std::round(m_engine->catCenterX() - (width() / 2.0)));
    const int targetY = static_cast<int>(std::round(m_engine->catCenterY() - (height() * 0.56)));
    if (x() != targetX || y() != targetY) {
        move(targetX, targetY);
    }

    if (!isVisible()) {
        show();
    }

    const QString spritePath = m_engine->currentSpriteResource();
    const QString state = m_engine->behaviorState();
    const bool facingLeft = m_engine->facingLeft();
    const double bounceY = m_engine->walkBounceY();

    const bool needsRepaint = (spritePath != m_lastSpritePath)
        || (state != m_lastState)
        || (facingLeft != m_lastFacingLeft)
        || (bounceY != m_lastBounceY)
        || m_engine->showSleepZ();

    if (needsRepaint) {
        m_lastSpritePath = spritePath;
        m_lastState = state;
        m_lastFacingLeft = facingLeft;
        m_lastBounceY = bounceY;
        update();
    }
}

void CatOverlayWindow::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    if (!m_engine || !m_engine->isInitialized()) {
        return;
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);

    // Ground shadow tuned per posture
    const int sw = m_engine->shadowWidth();
    const int sx = (width() - sw) / 2;
    const int sy = height() - 9;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 72));
    p.drawRoundedRect(sx, sy, sw, 8, 4.0, 4.0);

    // Crisp pixel-art cat sprite
    const QPixmap pm = spritePixmap(m_engine->currentSpriteResource());
    if (!pm.isNull()) {
        p.save();
        p.translate(0.0, m_engine->walkBounceY());
        if (!m_engine->facingLeft()) {
            p.translate(width(), 0.0);
            p.scale(-1.0, 1.0);
        }
        p.drawPixmap(rect(), pm);
        p.restore();
    }

    // Floating 'z' indicator while sleeping
    if (m_engine->showSleepZ()) {
        const double prog = m_engine->sleepZProgress();
        if (prog >= 0.0 && prog <= 1.0) {
            const double inv = 1.0 - prog;
            const double easeOut = 1.0 - (inv * inv);
            const double zy = 42.0 - 20.0 * easeOut;

            constexpr double fadeInSplit = 0.233;
            double alpha = 0.0;
            if (prog < fadeInSplit) {
                alpha = 0.75 * (prog / fadeInSplit);
            } else {
                alpha = 0.75 * (1.0 - (prog - fadeInSplit) / (1.0 - fadeInSplit));
            }

            QFont font(QStringLiteral("monospace"), 10, QFont::Bold);
            font.setStyleHint(QFont::Monospace);
            font.setPixelSize(12);
            p.setFont(font);
            p.setPen(QColor(229, 233, 240, static_cast<int>(alpha * 255.0)));

            const int zx = m_engine->facingLeft() ? 14 : (width() - 24);
            p.drawText(zx, static_cast<int>(std::round(zy)), QStringLiteral("z"));
        }
    }
}
