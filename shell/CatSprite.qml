import QtQuick

Item {
    id: root
    width: 116
    height: 104

    // Behavior states driven by shell.qml:
    // "chasing", "alert", "idle_stand", "idle_sit", "idle_groom", "idle_sleep"
    property string behaviorState: "idle_stand"
    property real walkPhase: 0.0
    property bool facingLeft: true
    property string assetsDir: ""

    // Internal frame counters for smooth idle cycles
    property int idleFrame: 0
    property int sitFrame: 0
    property int groomFrame: 0
    property int sleepFrame: 0
    property bool isBlinking: false

    // Standing tail swish (4-phase)
    Timer {
        interval: 340
        running: root.visible && root.behaviorState === "idle_stand"
        repeat: true
        onTriggered: root.idleFrame = (root.idleFrame + 1) % 4
    }

    // Sitting tail swish (4-phase)
    Timer {
        interval: 380
        running: root.visible && root.behaviorState === "idle_sit"
        repeat: true
        onTriggered: root.sitFrame = (root.sitFrame + 1) % 4
    }

    // Sitting grooming paw-wash animation
    Timer {
        interval: 260
        running: root.visible && root.behaviorState === "idle_groom"
        repeat: true
        onTriggered: root.groomFrame = (root.groomFrame + 1) % 2
    }

    // Sleeping slow breathing & tail curl
    Timer {
        interval: 950
        running: root.visible && root.behaviorState === "idle_sleep"
        repeat: true
        onTriggered: root.sleepFrame = (root.sleepFrame + 1) % 2
    }

    // Natural blink timer when standing or sitting
    Timer {
        id: blinkTimer
        interval: 3600
        running: root.visible && (root.behaviorState === "idle_stand" || root.behaviorState === "idle_sit")
        repeat: true
        onRunningChanged: {
            if (!running) {
                root.isBlinking = false
                blinkResetTimer.stop()
            }
        }
        onTriggered: {
            root.isBlinking = true
            blinkResetTimer.restart()
            blinkTimer.interval = 3200 + Math.random() * 2400
        }
    }

    Timer {
        id: blinkResetTimer
        interval: 150
        onTriggered: root.isBlinking = false
    }

    readonly property int walkFrameIndex: Math.floor(walkPhase * 8) % 8

    readonly property string spriteSource: {
        if (!assetsDir) return ""

        if (behaviorState === "chasing") {
            return assetsDir + "/mc_walk_" + walkFrameIndex + "@3x.png"
        }
        if (behaviorState === "alert") {
            return assetsDir + "/mc_alert@3x.png"
        }
        if (behaviorState === "idle_sleep") {
            return assetsDir + "/mc_sleep_" + sleepFrame + "@3x.png"
        }
        if (behaviorState === "idle_groom") {
            return assetsDir + "/mc_sit_groom_" + groomFrame + "@3x.png"
        }
        if (behaviorState === "idle_sit") {
            if (isBlinking) return assetsDir + "/mc_sit_blink@3x.png"
            return assetsDir + "/mc_sit_" + sitFrame + "@3x.png"
        }
        // Default: idle_stand
        if (isBlinking) return assetsDir + "/mc_blink@3x.png"
        return assetsDir + "/mc_idle_" + idleFrame + "@3x.png"
    }

    // Ground shadow tuned per posture
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height - 9
        width: root.behaviorState === "idle_sleep" ? 68 : (root.behaviorState.startsWith("idle_sit") || root.behaviorState === "idle_groom" ? 50 : 58)
        height: 8
        radius: 4
        color: "#00000048"

        Behavior on width {
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
    }

    // Crisp pixel-art cat sprite with speed-synced gait bounce
    Item {
        id: spriteContainer
        width: root.width
        height: root.height
        x: 0
        y: root.behaviorState === "chasing" ? Math.round(-Math.abs(Math.sin(root.walkPhase * Math.PI * 2.0)) * 2.0) : 0

        transform: Scale {
            // Rendered model faces left by default
            xScale: root.facingLeft ? 1 : -1
            origin.x: root.width / 2
        }

        Image {
            anchors.fill: parent
            source: root.spriteSource
            smooth: false
            mipmap: false
            cache: true
            fillMode: Image.PreserveAspectFit
        }
    }

    // Subtle classic oneko floating 'z' indicator only while sleeping
    Text {
        id: sleepZzz
        visible: root.behaviorState === "idle_sleep"
        text: "z"
        color: "#E5E9F0"
        font.family: "monospace"
        font.pixelSize: 12
        font.bold: true
        x: root.facingLeft ? 14 : root.width - 24
        y: 38
        opacity: 0

        SequentialAnimation {
            running: root.visible && root.behaviorState === "idle_sleep"
            loops: Animation.Infinite
            onRunningChanged: {
                if (!running) sleepZzz.opacity = 0
            }
            ParallelAnimation {
                NumberAnimation { target: sleepZzz; property: "y"; from: 42; to: 22; duration: 1500; easing.type: Easing.OutQuad }
                SequentialAnimation {
                    NumberAnimation { target: sleepZzz; property: "opacity"; from: 0.0; to: 0.75; duration: 350 }
                    NumberAnimation { target: sleepZzz; property: "opacity"; from: 0.75; to: 0.0; duration: 1150 }
                }
            }
            PauseAnimation { duration: 400 }
        }
    }
}
