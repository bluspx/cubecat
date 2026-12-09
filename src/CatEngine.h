#pragma once

#include <QPointF>
#include <QString>
#include <QStringList>

/**
 * Pure physics, state machine, and animation timing engine for CubeCat.
 * Mirrors the oneko-inspired behavior of shell/shell.qml and CatSprite.qml.
 */
class CatEngine {
public:
    CatEngine();

    static const QStringList &availableSkins();
    static bool isValidSkin(const QString &skin);
    static QString configFilePath();

    QString loadSavedSkin() const;
    bool saveSkin(const QString &skin) const;

    void setSkin(const QString &skin);
    QString currentSkin() const { return m_skin; }

    void setPaused(bool paused);
    bool isPaused() const { return m_paused; }

    void initCursor(double x, double y);
    void updateCursor(double x, double y);
    void step(double dtSeconds);

    bool isInitialized() const { return m_initialized; }
    bool isIdleState() const;
    bool needsHighRefresh() const;

    double catCenterX() const { return m_catCenterX; }
    double catCenterY() const { return m_catCenterY; }
    QString behaviorState() const { return m_behaviorState; }
    bool facingLeft() const { return m_facingLeft; }
    double walkPhase() const { return m_walkPhase; }
    double walkBounceY() const;
    int shadowWidth() const;

    QString currentSpriteResource() const;

    // Sleep floating 'z' indicator state
    bool showSleepZ() const { return m_behaviorState == QLatin1String("idle_sleep"); }
    double sleepZProgress() const; // [0, 1) within active 1500ms float; -1 during 400ms pause

    // Tuning constants
    static constexpr double kStopDistance = 76.0;
    static constexpr double kWakeDistance = 104.0;
    static constexpr double kMaxChaseSpeed = 680.0;
    static constexpr double kMinChaseSpeed = 65.0;
    static constexpr int kSpriteWidth = 116;
    static constexpr int kSpriteHeight = 104;

private:
    void wakeCat(double dx);
    void advanceIdleState(double dt);
    void advanceSpriteTimers(double dt);
    double nextBlinkDelay() const;

    QString m_skin = QStringLiteral("jellie");
    bool m_initialized = false;
    bool m_paused = false;

    double m_rawMouseX = 600.0;
    double m_rawMouseY = 450.0;
    double m_smoothMouseX = 600.0;
    double m_smoothMouseY = 450.0;

    double m_catCenterX = 540.0;
    double m_catCenterY = 450.0;
    double m_vx = 0.0;
    double m_vy = 0.0;

    QString m_behaviorState = QStringLiteral("idle_stand");
    double m_idleSeconds = 0.0;
    double m_alertSeconds = 0.0;
    double m_groomCooldown = 3.2;
    double m_groomRemaining = 0.0;
    double m_walkPhase = 0.0;
    bool m_facingLeft = true;
    double m_flipCooldown = 0.0;

    // Sprite frame counters & blink timers
    int m_idleFrame = 0;
    int m_sitFrame = 0;
    int m_groomFrame = 0;
    int m_sleepFrame = 0;
    double m_frameAccum = 0.0;
    bool m_isBlinking = false;
    double m_blinkTimer = 3.6;
    double m_blinkRemaining = 0.0;
    double m_sleepZClock = 0.0;
};
