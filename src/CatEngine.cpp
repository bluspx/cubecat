#include "CatEngine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;

double randUnit() {
    return QRandomGenerator::global()->generateDouble();
}
} // namespace

CatEngine::CatEngine() {
    m_skin = loadSavedSkin();
}

const QStringList &CatEngine::availableSkins() {
    static const QStringList kSkins = {
        QStringLiteral("all_black"),
        QStringLiteral("black"),
        QStringLiteral("british_shorthair"),
        QStringLiteral("calico"),
        QStringLiteral("jellie"),
        QStringLiteral("persian"),
        QStringLiteral("ragdoll"),
        QStringLiteral("red"),
        QStringLiteral("siamese"),
        QStringLiteral("tabby"),
        QStringLiteral("white"),
    };
    return kSkins;
}

bool CatEngine::isValidSkin(const QString &skin) {
    return availableSkins().contains(skin.trimmed().toLower());
}

QString CatEngine::configFilePath() {
#ifdef Q_OS_WIN
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(base).filePath(QStringLiteral("config.json"));
#else
    const QString xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = !xdgConfig.isEmpty()
        ? xdgConfig
        : QDir::home().filePath(QStringLiteral(".config"));
    return QDir(base).filePath(QStringLiteral("minecraft-cat/config.json"));
#endif
}

QString CatEngine::loadSavedSkin() const {
    QFile file(configFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return QStringLiteral("jellie");
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return QStringLiteral("jellie");
    }
    const QString skin = doc.object().value(QStringLiteral("skin")).toString().trimmed().toLower();
    return isValidSkin(skin) ? skin : QStringLiteral("jellie");
}

bool CatEngine::saveSkin(const QString &skin) const {
    const QString normalized = skin.trimmed().toLower();
    if (!isValidSkin(normalized)) {
        return false;
    }
    const QString path = configFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("skin"), normalized);
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

void CatEngine::setSkin(const QString &skin) {
    const QString normalized = skin.trimmed().toLower();
    if (isValidSkin(normalized)) {
        m_skin = normalized;
    }
}

void CatEngine::setPaused(bool paused) {
    m_paused = paused;
    if (paused) {
        m_vx = 0.0;
        m_vy = 0.0;
        m_behaviorState = QStringLiteral("idle_sleep");
        m_idleSeconds = 12.0;
    } else if (m_initialized) {
        m_idleSeconds = 0.0;
        m_behaviorState = QStringLiteral("idle_stand");
    }
}

void CatEngine::initCursor(double x, double y) {
    m_rawMouseX = x;
    m_rawMouseY = y;
    m_smoothMouseX = x;
    m_smoothMouseY = y;
    m_catCenterX = x - kStopDistance;
    m_catCenterY = y + 8.0;
    m_initialized = true;
}

void CatEngine::updateCursor(double x, double y) {
    m_rawMouseX = x;
    m_rawMouseY = y;
    if (!m_initialized) {
        initCursor(x, y);
        return;
    }
    if (m_paused) {
        return;
    }
    if (isIdleState()) {
        const double dx = x - m_catCenterX;
        const double dy = y - m_catCenterY;
        if (std::hypot(dx, dy) > kWakeDistance) {
            wakeCat(dx);
        } else {
            m_smoothMouseX = x;
            m_smoothMouseY = y;
        }
    }
}

bool CatEngine::isIdleState() const {
    return m_behaviorState != QLatin1String("chasing")
        && m_behaviorState != QLatin1String("alert");
}

bool CatEngine::needsHighRefresh() const {
    return m_initialized && !m_paused && !isIdleState();
}

void CatEngine::wakeCat(double dx) {
    const bool wasResting = (m_behaviorState == QLatin1String("idle_sit")
                             || m_behaviorState == QLatin1String("idle_groom")
                             || m_behaviorState == QLatin1String("idle_sleep"));
    m_idleSeconds = 0.0;
    m_groomRemaining = 0.0;
    m_isBlinking = false;
    if (std::abs(dx) > 6.0) {
        m_facingLeft = (dx < 0.0);
    }
    if (wasResting) {
        m_behaviorState = QStringLiteral("alert");
        m_alertSeconds = 0.14;
    } else {
        m_behaviorState = QStringLiteral("chasing");
    }
    m_frameAccum = 0.0;
}

void CatEngine::advanceIdleState(double dt) {
    if (m_paused) {
        m_behaviorState = QStringLiteral("idle_sleep");
        return;
    }

    const QString prevState = m_behaviorState;
    m_idleSeconds += dt;

    if (m_behaviorState == QLatin1String("idle_groom")) {
        m_groomRemaining -= dt;
        if (m_groomRemaining <= 0.0) {
            m_behaviorState = QStringLiteral("idle_sit");
            m_groomCooldown = 4.5 + randUnit() * 3.0;
        }
    } else if (m_idleSeconds >= 12.0) {
        m_behaviorState = QStringLiteral("idle_sleep");
    } else if (m_idleSeconds >= 2.4) {
        m_behaviorState = QStringLiteral("idle_sit");
        m_groomCooldown -= dt;
        if (m_groomCooldown <= 0.0 && m_idleSeconds < 9.5) {
            m_behaviorState = QStringLiteral("idle_groom");
            m_groomRemaining = 1.45;
        }
    } else {
        m_behaviorState = QStringLiteral("idle_stand");
    }

    if (m_behaviorState != prevState) {
        m_frameAccum = 0.0;
        if (m_behaviorState == QLatin1String("idle_sleep")) {
            m_sleepZClock = 0.0;
        }
    }
}

double CatEngine::nextBlinkDelay() const {
    return 3.2 + randUnit() * 2.4;
}

void CatEngine::advanceSpriteTimers(double dt) {
    m_frameAccum += dt;

    if (m_behaviorState == QLatin1String("idle_stand")) {
        while (m_frameAccum >= 0.34) {
            m_frameAccum -= 0.34;
            m_idleFrame = (m_idleFrame + 1) % 4;
        }
    } else if (m_behaviorState == QLatin1String("idle_sit")) {
        while (m_frameAccum >= 0.38) {
            m_frameAccum -= 0.38;
            m_sitFrame = (m_sitFrame + 1) % 4;
        }
    } else if (m_behaviorState == QLatin1String("idle_groom")) {
        while (m_frameAccum >= 0.26) {
            m_frameAccum -= 0.26;
            m_groomFrame = (m_groomFrame + 1) % 2;
        }
    } else if (m_behaviorState == QLatin1String("idle_sleep")) {
        while (m_frameAccum >= 0.95) {
            m_frameAccum -= 0.95;
            m_sleepFrame = (m_sleepFrame + 1) % 2;
        }
        m_sleepZClock = std::fmod(m_sleepZClock + dt, 1.9);
    }

    if (m_behaviorState == QLatin1String("idle_stand")
        || m_behaviorState == QLatin1String("idle_sit")) {
        if (m_isBlinking) {
            m_blinkRemaining -= dt;
            if (m_blinkRemaining <= 0.0) {
                m_isBlinking = false;
            }
        } else {
            m_blinkTimer -= dt;
            if (m_blinkTimer <= 0.0) {
                m_isBlinking = true;
                m_blinkRemaining = 0.15;
                m_blinkTimer = nextBlinkDelay();
            }
        }
    } else {
        m_isBlinking = false;
    }
}

void CatEngine::step(double dtSeconds) {
    if (!m_initialized) {
        return;
    }

    const double dt = std::min(dtSeconds, 0.05);
    if (dt <= 0.0) {
        return;
    }

    advanceSpriteTimers(dt);

    if (m_paused) {
        m_behaviorState = QStringLiteral("idle_sleep");
        return;
    }

    if (isIdleState()) {
        advanceIdleState(dt);
        return;
    }

    if (m_flipCooldown > 0.0) {
        m_flipCooldown = std::max(0.0, m_flipCooldown - dt);
    }

    const double mouseAlpha = std::min(1.0, 38.0 * dt);
    m_smoothMouseX += (m_rawMouseX - m_smoothMouseX) * mouseAlpha;
    m_smoothMouseY += (m_rawMouseY - m_smoothMouseY) * mouseAlpha;

    const double dx = m_smoothMouseX - m_catCenterX;
    const double dy = m_smoothMouseY - m_catCenterY;
    const double dist = std::hypot(dx, dy);

    if (m_behaviorState == QLatin1String("alert")) {
        m_alertSeconds -= dt;
        m_vx *= std::exp(-16.0 * dt);
        m_vy *= std::exp(-16.0 * dt);
        if (std::abs(dx) > 6.0) {
            m_facingLeft = (dx < 0.0);
        }
        if (m_alertSeconds <= 0.0) {
            m_behaviorState = QStringLiteral("chasing");
        }
        return;
    }

    const double goalDist = std::max(0.0, dist - kStopDistance);

    double desiredVx = 0.0;
    double desiredVy = 0.0;
    if (dist > 0.5 && goalDist > 1.0) {
        double targetSpeed = 0.0;
        if (goalDist > 300.0) {
            targetSpeed = kMaxChaseSpeed;
        } else if (goalDist > 42.0) {
            targetSpeed = 160.0 + (goalDist - 42.0) * (kMaxChaseSpeed - 160.0) / 258.0;
        } else {
            targetSpeed = std::max(kMinChaseSpeed, goalDist * 3.8);
        }
        desiredVx = (dx / dist) * targetSpeed;
        desiredVy = (dy / dist) * targetSpeed;
    }

    const double currentSpeed = std::hypot(m_vx, m_vy);
    const double desiredSpeed = std::hypot(desiredVx, desiredVy);
    const double steerRate = (desiredSpeed > currentSpeed) ? 11.5 : 15.5;
    const double steerAlpha = std::min(1.0, steerRate * dt);

    m_vx += (desiredVx - m_vx) * steerAlpha;
    m_vy += (desiredVy - m_vy) * steerAlpha;

    m_catCenterX += m_vx * dt;
    m_catCenterY += m_vy * dt;

    const double actualSpeed = std::hypot(m_vx, m_vy);

    if (m_flipCooldown <= 0.0) {
        bool wantLeft = m_facingLeft;
        if (m_vx < -28.0) {
            wantLeft = true;
        } else if (m_vx > 28.0) {
            wantLeft = false;
        }
        if (wantLeft != m_facingLeft) {
            m_facingLeft = wantLeft;
            m_flipCooldown = 0.12;
        }
    }

    const double strideCyclesPerSec = std::max(1.3, actualSpeed / 125.0);
    m_walkPhase = std::fmod(m_walkPhase + strideCyclesPerSec * dt, 1.0);

    if (dist <= kStopDistance + 6.0 && actualSpeed < 32.0) {
        m_vx = 0.0;
        m_vy = 0.0;
        m_smoothMouseX = m_rawMouseX;
        m_smoothMouseY = m_rawMouseY;
        m_idleSeconds = 0.0;
        m_groomCooldown = 3.0 + randUnit() * 2.0;
        m_behaviorState = QStringLiteral("idle_stand");
        m_frameAccum = 0.0;
    }
}

double CatEngine::walkBounceY() const {
    if (m_behaviorState != QLatin1String("chasing")) {
        return 0.0;
    }
    return std::round(-std::abs(std::sin(m_walkPhase * kPi * 2.0)) * 2.0);
}

int CatEngine::shadowWidth() const {
    if (m_behaviorState == QLatin1String("idle_sleep")) {
        return 68;
    }
    if (m_behaviorState.startsWith(QLatin1String("idle_sit"))
        || m_behaviorState == QLatin1String("idle_groom")) {
        return 50;
    }
    return 58;
}

double CatEngine::sleepZProgress() const {
    if (m_sleepZClock > 1.5) {
        return -1.0;
    }
    return m_sleepZClock / 1.5;
}

QString CatEngine::currentSpriteResource() const {
    const QString base = QStringLiteral(":/assets/mc_skins/rendered/%1/").arg(m_skin);
    if (m_behaviorState == QLatin1String("chasing")) {
        const int idx = static_cast<int>(std::floor(m_walkPhase * 8.0)) % 8;
        return base + QStringLiteral("mc_walk_%1@3x.png").arg(idx);
    }
    if (m_behaviorState == QLatin1String("alert")) {
        return base + QStringLiteral("mc_alert@3x.png");
    }
    if (m_behaviorState == QLatin1String("idle_sleep")) {
        return base + QStringLiteral("mc_sleep_%1@3x.png").arg(m_sleepFrame);
    }
    if (m_behaviorState == QLatin1String("idle_groom")) {
        return base + QStringLiteral("mc_sit_groom_%1@3x.png").arg(m_groomFrame);
    }
    if (m_behaviorState == QLatin1String("idle_sit")) {
        if (m_isBlinking) {
            return base + QStringLiteral("mc_sit_blink@3x.png");
        }
        return base + QStringLiteral("mc_sit_%1@3x.png").arg(m_sitFrame);
    }
    if (m_isBlinking) {
        return base + QStringLiteral("mc_blink@3x.png");
    }
    return base + QStringLiteral("mc_idle_%1@3x.png").arg(m_idleFrame);
}
