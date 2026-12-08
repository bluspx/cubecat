import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io

ShellRoot {
    id: shellRoot

    // Shared global compositor coordinates across all monitors
    property string currentSkinDir: "file://" + Quickshell.shellDir + "/../assets/mc_skins/rendered/jellie"
    property bool cursorInitialized: false

    // Raw & smoothed global cursor position
    property real rawMouseX: 600
    property real rawMouseY: 450
    property real smoothMouseX: 600
    property real smoothMouseY: 450

    // Cat center in global screen coordinates
    property real catCenterX: 540
    property real catCenterY: 450
    property real vx: 0
    property real vy: 0

    // Oneko-inspired behavior state machine:
    // "chasing", "alert", "idle_stand", "idle_sit", "idle_groom", "idle_sleep"
    property string behaviorState: "idle_stand"
    property real idleSeconds: 0.0
    property real alertSeconds: 0.0
    property real groomCooldown: 3.2
    property real groomRemaining: 0.0
    property real walkPhase: 0.0
    property bool facingLeft: true
    property real flipCooldown: 0.0

    // Tuning constants for lifelike feline motion
    readonly property real stopDistance: 76.0
    readonly property real wakeDistance: 104.0
    readonly property real maxChaseSpeed: 680.0
    readonly property real minChaseSpeed: 65.0
    readonly property bool isIdleState: behaviorState !== "chasing" && behaviorState !== "alert"

    function wakeCat(dx) {
        var wasResting = (behaviorState === "idle_sit"
                          || behaviorState === "idle_groom"
                          || behaviorState === "idle_sleep")
        idleSeconds = 0.0
        groomRemaining = 0.0
        if (Math.abs(dx) > 6) {
            facingLeft = (dx < 0)
        }
        if (wasResting) {
            behaviorState = "alert"
            alertSeconds = 0.14
        } else {
            behaviorState = "chasing"
        }
    }

    function advanceIdleState(dt) {
        idleSeconds += dt
        if (behaviorState === "idle_groom") {
            groomRemaining -= dt
            if (groomRemaining <= 0) {
                behaviorState = "idle_sit"
                groomCooldown = 4.5 + Math.random() * 3.0
            }
        } else if (idleSeconds >= 12.0) {
            behaviorState = "idle_sleep"
        } else if (idleSeconds >= 2.4) {
            behaviorState = "idle_sit"
            groomCooldown -= dt
            if (groomCooldown <= 0 && idleSeconds < 9.5) {
                behaviorState = "idle_groom"
                groomRemaining = 1.45
            }
        } else {
            behaviorState = "idle_stand"
        }
    }

    // Lightweight 10Hz state timer while resting (saves full-refresh FrameAnimation work)
    Timer {
        interval: 100
        repeat: true
        running: shellRoot.cursorInitialized && shellRoot.isIdleState
        onTriggered: shellRoot.advanceIdleState(0.1)
    }

    FrameAnimation {
        running: shellRoot.cursorInitialized && !shellRoot.isIdleState
        onTriggered: {
            var dt = Math.min(frameTime, 0.05)
            if (dt <= 0) return

            if (shellRoot.flipCooldown > 0) {
                shellRoot.flipCooldown = Math.max(0, shellRoot.flipCooldown - dt)
            }

            // Interpolate 125Hz cursor polling smoothly up to display refresh rate (e.g. 144Hz)
            var mouseAlpha = Math.min(1.0, 38.0 * dt)
            shellRoot.smoothMouseX += (shellRoot.rawMouseX - shellRoot.smoothMouseX) * mouseAlpha
            shellRoot.smoothMouseY += (shellRoot.rawMouseY - shellRoot.smoothMouseY) * mouseAlpha

            var dx = shellRoot.smoothMouseX - shellRoot.catCenterX
            var dy = shellRoot.smoothMouseY - shellRoot.catCenterY
            var dist = Math.hypot(dx, dy)

            // 1. Alert / Wake-up reaction before sprinting
            if (shellRoot.behaviorState === "alert") {
                shellRoot.alertSeconds -= dt
                shellRoot.vx *= Math.exp(-16.0 * dt)
                shellRoot.vy *= Math.exp(-16.0 * dt)
                if (Math.abs(dx) > 6) {
                    shellRoot.facingLeft = (dx < 0)
                }
                if (shellRoot.alertSeconds <= 0) {
                    shellRoot.behaviorState = "chasing"
                }
                return
            }

            // 2. Chasing state: smooth feline acceleration, curved steering, and soft arrival
            var goalDist = Math.max(0.0, dist - shellRoot.stopDistance)

            var desiredVx = 0.0
            var desiredVy = 0.0
            if (dist > 0.5 && goalDist > 1.0) {
                var targetSpeed = 0.0
                if (goalDist > 300.0) {
                    targetSpeed = shellRoot.maxChaseSpeed
                } else if (goalDist > 42.0) {
                    targetSpeed = 160.0 + (goalDist - 42.0) * (shellRoot.maxChaseSpeed - 160.0) / 258.0
                } else {
                    targetSpeed = Math.max(shellRoot.minChaseSpeed, goalDist * 3.8)
                }
                desiredVx = (dx / dist) * targetSpeed
                desiredVy = (dy / dist) * targetSpeed
            }

            var currentSpeed = Math.hypot(shellRoot.vx, shellRoot.vy)
            var desiredSpeed = Math.hypot(desiredVx, desiredVy)
            var steerRate = (desiredSpeed > currentSpeed) ? 11.5 : 15.5
            var steerAlpha = Math.min(1.0, steerRate * dt)

            shellRoot.vx += (desiredVx - shellRoot.vx) * steerAlpha
            shellRoot.vy += (desiredVy - shellRoot.vy) * steerAlpha

            shellRoot.catCenterX += shellRoot.vx * dt
            shellRoot.catCenterY += shellRoot.vy * dt

            var actualSpeed = Math.hypot(shellRoot.vx, shellRoot.vy)

            // Facing direction with hysteresis + cooldown to prevent vertical-chase flicker
            if (shellRoot.flipCooldown <= 0) {
                var wantLeft = shellRoot.facingLeft
                if (shellRoot.vx < -28.0) wantLeft = true
                else if (shellRoot.vx > 28.0) wantLeft = false
                if (wantLeft !== shellRoot.facingLeft) {
                    shellRoot.facingLeft = wantLeft
                    shellRoot.flipCooldown = 0.12
                }
            }

            // Advance 8-frame walk cycle proportional to ground speed
            var strideCyclesPerSec = Math.max(1.3, actualSpeed / 125.0)
            shellRoot.walkPhase = (shellRoot.walkPhase + strideCyclesPerSec * dt) % 1.0

            // Arrive smoothly when settled inside stopDistance
            if (dist <= shellRoot.stopDistance + 6.0 && actualSpeed < 32.0) {
                shellRoot.vx = 0
                shellRoot.vy = 0
                shellRoot.smoothMouseX = shellRoot.rawMouseX
                shellRoot.smoothMouseY = shellRoot.rawMouseY
                shellRoot.idleSeconds = 0.0
                shellRoot.groomCooldown = 3.0 + Math.random() * 2.0
                shellRoot.behaviorState = "idle_stand"
            }
        }
    }

    // One transparent click-through overlay window per connected monitor
    Variants {
        model: Quickshell.screens

        PanelWindow {
            id: overlayWindow
            required property var modelData
            screen: modelData
            anchors { top: true; bottom: true; left: true; right: true }
            color: "transparent"

            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
            exclusionMode: ExclusionMode.Ignore
            mask: Region {}

            readonly property real screenX: modelData.x !== undefined ? modelData.x : 0
            readonly property real screenY: modelData.y !== undefined ? modelData.y : 0
            readonly property real localCatX: shellRoot.catCenterX - screenX - (catSprite.width / 2)
            readonly property real localCatY: shellRoot.catCenterY - screenY - (catSprite.height * 0.56)

            CatSprite {
                id: catSprite
                visible: shellRoot.cursorInitialized
                    && localCatX + width >= -20
                    && localCatX <= overlayWindow.width + 20
                    && localCatY + height >= -20
                    && localCatY <= overlayWindow.height + 20
                x: localCatX
                y: localCatY
                assetsDir: shellRoot.currentSkinDir
                behaviorState: shellRoot.behaviorState
                walkPhase: shellRoot.walkPhase
                facingLeft: shellRoot.facingLeft
            }
        }
    }

    // Background Hyprland cursor & skin IPC daemon
    Process {
        id: daemonProcess
        command: {
            var daemonPath = Quickshell.env("MC_CAT_DAEMON_PATH")
                || (Quickshell.shellDir + "/../daemon/cat_daemon.py")
            var skinArg = Quickshell.env("MC_CAT_INITIAL_SKIN")
            if (skinArg && skinArg.length > 0) {
                return ["python3", "-u", daemonPath, "--skin", skinArg]
            }
            return ["python3", "-u", daemonPath]
        }
        running: true

        stdout: SplitParser {
            onRead: function(line) {
                var str = String(line).trim()
                if (!str || str.charAt(0) !== "{") return

                try {
                    var msg = JSON.parse(str)
                    if (msg.type === "init_cursor") {
                        shellRoot.rawMouseX = msg.x
                        shellRoot.rawMouseY = msg.y
                        shellRoot.smoothMouseX = msg.x
                        shellRoot.smoothMouseY = msg.y
                        shellRoot.catCenterX = msg.x - 76
                        shellRoot.catCenterY = msg.y + 8
                        shellRoot.cursorInitialized = true
                    } else if (msg.type === "cursor") {
                        shellRoot.rawMouseX = msg.x
                        shellRoot.rawMouseY = msg.y
                        if (!shellRoot.cursorInitialized) {
                            shellRoot.smoothMouseX = msg.x
                            shellRoot.smoothMouseY = msg.y
                            shellRoot.catCenterX = msg.x - 76
                            shellRoot.catCenterY = msg.y + 8
                            shellRoot.cursorInitialized = true
                        } else if (shellRoot.isIdleState) {
                            var dx = msg.x - shellRoot.catCenterX
                            var dy = msg.y - shellRoot.catCenterY
                            if (Math.hypot(dx, dy) > shellRoot.wakeDistance) {
                                shellRoot.wakeCat(dx)
                            } else {
                                shellRoot.smoothMouseX = msg.x
                                shellRoot.smoothMouseY = msg.y
                            }
                        }
                    } else if (msg.type === "skin") {
                        shellRoot.currentSkinDir = "file://" + msg.dir
                    }
                } catch (e) {
                    console.log("JSON parse error:", e, str)
                }
            }
        }
    }
}
