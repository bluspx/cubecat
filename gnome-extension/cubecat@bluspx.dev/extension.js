import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import St from 'gi://St';

import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const SKINS = [
    'all_black',
    'black',
    'british_shorthair',
    'calico',
    'jellie',
    'persian',
    'ragdoll',
    'red',
    'siamese',
    'tabby',
    'white',
];

const SPRITE_W = 116;
const SPRITE_H = 104;
const STOP_DISTANCE = 76.0;
const WAKE_DISTANCE = 104.0;
const MAX_CHASE_SPEED = 680.0;
const MIN_CHASE_SPEED = 65.0;

export default class CubeCatExtension extends Extension {
    enable() {
        this._skinsDir = this._resolveSkinsDir();
        this._configPath = this._resolveConfigPath();
        this._skin = this._loadSavedSkin();
        this._paused = false;

        this._cursorInitialized = false;
        this._rawMouseX = 600;
        this._rawMouseY = 450;
        this._smoothMouseX = 600;
        this._smoothMouseY = 450;
        this._catCenterX = 524;
        this._catCenterY = 458;
        this._vx = 0;
        this._vy = 0;

        this._behaviorState = 'idle_stand';
        this._idleSeconds = 0;
        this._alertSeconds = 0;
        this._groomCooldown = 3.2;
        this._groomRemaining = 0;
        this._walkPhase = 0;
        this._facingLeft = true;
        this._flipCooldown = 0;

        this._idleFrame = 0;
        this._sitFrame = 0;
        this._groomFrame = 0;
        this._sleepFrame = 0;
        this._frameAccum = 0;
        this._isBlinking = false;
        this._blinkTimer = 3.6;
        this._blinkRemaining = 0;
        this._sleepZClock = 0;

        this._lastSpriteUri = '';
        this._lastFacingLeft = true;
        this._lastShadowW = -1;
        this._lastPointerX = -1;
        this._lastPointerY = -1;
        this._lastMoveUs = GLib.get_monotonic_time();
        this._lastTickUs = this._lastMoveUs;
        this._currentIntervalMs = 16;

        this._buildOverlay();
        this._buildPanelButton();
        this._watchConfigFile();

        const [px, py] = global.get_pointer();
        this._initCursor(px, py);
        this._syncOverlay();
        this._scheduleTick(16);
    }

    disable() {
        if (this._tickSourceId) {
            GLib.Source.remove(this._tickSourceId);
            this._tickSourceId = 0;
        }
        if (this._configMonitor) {
            this._configMonitor.cancel();
            this._configMonitor = null;
        }
        if (this._panelButton) {
            this._panelButton.destroy();
            this._panelButton = null;
        }
        if (this._container) {
            Main.layoutManager.uiGroup.remove_child(this._container);
            this._container.destroy();
            this._container = null;
        }
        this._spriteActor = null;
        this._shadowActor = null;
        this._sleepLabel = null;
        this._skinItems = null;
    }

    _resolveSkinsDir() {
        const bundled = GLib.build_filenamev([this.path, 'assets', 'mc_skins', 'rendered']);
        if (GLib.file_test(bundled, GLib.FileTest.IS_DIR)) {
            return bundled;
        }
        return GLib.build_filenamev([GLib.get_home_dir(), 'projects', 'minecraft-cat', 'assets', 'mc_skins', 'rendered']);
    }

    _resolveConfigPath() {
        const xdg = GLib.getenv('XDG_CONFIG_HOME') || GLib.build_filenamev([GLib.get_home_dir(), '.config']);
        return GLib.build_filenamev([xdg, 'minecraft-cat', 'config.json']);
    }

    _loadSavedSkin() {
        try {
            const file = Gio.File.new_for_path(this._configPath);
            if (file.query_exists(null)) {
                const [ok, bytes] = file.load_contents(null);
                if (ok) {
                    const parsed = JSON.parse(new TextDecoder().decode(bytes));
                    const name = String(parsed.skin || '').trim().toLowerCase();
                    if (SKINS.includes(name)) {
                        return name;
                    }
                }
            }
        } catch (_e) {
            // Fall back to default skin
        }
        return 'jellie';
    }

    _saveSkin(skin) {
        try {
            const dir = GLib.path_get_dirname(this._configPath);
            GLib.mkdir_with_parents(dir, 0o755);
            const payload = JSON.stringify({skin}, null, 2);
            GLib.file_set_contents(this._configPath, payload);
        } catch (_e) {
            // Ignore write errors
        }
    }

    _watchConfigFile() {
        try {
            const dir = GLib.path_get_dirname(this._configPath);
            GLib.mkdir_with_parents(dir, 0o755);
            const file = Gio.File.new_for_path(this._configPath);
            this._configMonitor = file.monitor_file(Gio.FileMonitorFlags.NONE, null);
            this._configMonitor.connect('changed', (_mon, _file, _other, eventType) => {
                if (eventType === Gio.FileMonitorEvent.CHANGES_DONE_HINT ||
                    eventType === Gio.FileMonitorEvent.CREATED) {
                    const nextSkin = this._loadSavedSkin();
                    if (nextSkin !== this._skin) {
                        this._setSkin(nextSkin, false);
                    }
                }
            });
        } catch (_e) {
            this._configMonitor = null;
        }
    }

    _buildOverlay() {
        this._container = new St.Widget({
            reactive: false,
            can_focus: false,
            width: SPRITE_W,
            height: SPRITE_H,
        });

        this._shadowActor = new St.Widget({
            style_class: 'cubecat-shadow',
            reactive: false,
            width: 58,
            height: 8,
        });
        this._shadowActor.set_position(Math.round((SPRITE_W - 58) / 2), SPRITE_H - 9);
        this._container.add_child(this._shadowActor);

        this._spriteActor = new St.Widget({
            reactive: false,
            width: SPRITE_W,
            height: SPRITE_H,
        });
        this._spriteActor.set_pivot_point(0.5, 0.5);
        this._container.add_child(this._spriteActor);

        this._sleepLabel = new St.Label({
            text: 'z',
            style_class: 'cubecat-sleep-z',
            reactive: false,
            visible: false,
        });
        this._container.add_child(this._sleepLabel);

        Main.layoutManager.uiGroup.add_child(this._container);
    }

    _buildPanelButton() {
        this._panelButton = new PanelMenu.Button(0.0, 'CubeCat', false);
        this._panelIcon = new St.Icon({
            gicon: Gio.icon_new_for_string(`${this._skinsDir}/${this._skin}/mc_idle_0@3x.png`),
            style_class: 'system-status-icon',
        });
        this._panelButton.add_child(this._panelIcon);

        this._pauseItem = new PopupMenu.PopupSwitchMenuItem('Sleep / Pause', false);
        this._pauseItem.connect('toggled', (_item, state) => {
            this._paused = state;
            if (state) {
                this._vx = 0;
                this._vy = 0;
                this._behaviorState = 'idle_sleep';
                this._idleSeconds = 12.0;
            } else {
                this._idleSeconds = 0;
                this._behaviorState = 'idle_stand';
            }
            this._syncOverlay();
        });
        this._panelButton.menu.addMenuItem(this._pauseItem);
        this._panelButton.menu.addMenuItem(new PopupMenu.PopupSeparatorMenuItem());

        const skinSub = new PopupMenu.PopupSubMenuMenuItem('Cat Skin');
        this._skinItems = new Map();
        for (const skin of SKINS) {
            const item = new PopupMenu.PopupMenuItem(skin);
            item.setOrnament(skin === this._skin ? PopupMenu.Ornament.CHECK : PopupMenu.Ornament.NONE);
            item.connect('activate', () => this._setSkin(skin, true));
            skinSub.menu.addMenuItem(item);
            this._skinItems.set(skin, item);
        }
        this._panelButton.menu.addMenuItem(skinSub);

        Main.panel.addToStatusArea(this.uuid, this._panelButton);
    }

    _setSkin(skin, persist) {
        if (!SKINS.includes(skin)) {
            return;
        }
        this._skin = skin;
        if (persist) {
            this._saveSkin(skin);
        }
        if (this._panelIcon) {
            this._panelIcon.gicon = Gio.icon_new_for_string(`${this._skinsDir}/${this._skin}/mc_idle_0@3x.png`);
        }
        if (this._skinItems) {
            for (const [name, item] of this._skinItems.entries()) {
                item.setOrnament(name === skin ? PopupMenu.Ornament.CHECK : PopupMenu.Ornament.NONE);
            }
        }
        this._lastSpriteUri = '';
        this._syncOverlay();
    }

    _initCursor(x, y) {
        this._rawMouseX = x;
        this._rawMouseY = y;
        this._smoothMouseX = x;
        this._smoothMouseY = y;
        this._catCenterX = x - STOP_DISTANCE;
        this._catCenterY = y + 8;
        this._lastPointerX = x;
        this._lastPointerY = y;
        this._cursorInitialized = true;
    }

    _isIdleState() {
        return this._behaviorState !== 'chasing' && this._behaviorState !== 'alert';
    }

    _wakeCat(dx) {
        const wasResting = this._behaviorState === 'idle_sit' ||
            this._behaviorState === 'idle_groom' ||
            this._behaviorState === 'idle_sleep';
        this._idleSeconds = 0;
        this._groomRemaining = 0;
        this._isBlinking = false;
        if (Math.abs(dx) > 6) {
            this._facingLeft = dx < 0;
        }
        if (wasResting) {
            this._behaviorState = 'alert';
            this._alertSeconds = 0.14;
        } else {
            this._behaviorState = 'chasing';
        }
        this._frameAccum = 0;
    }

    _scheduleTick(intervalMs) {
        if (this._tickSourceId) {
            GLib.Source.remove(this._tickSourceId);
            this._tickSourceId = 0;
        }
        this._currentIntervalMs = intervalMs;
        this._tickSourceId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, intervalMs, () => {
            this._onTick();
            return GLib.SOURCE_CONTINUE;
        });
    }

    _onTick() {
        const nowUs = GLib.get_monotonic_time();
        const dt = Math.min((nowUs - this._lastTickUs) / 1000000.0, 0.05);
        this._lastTickUs = nowUs;
        if (dt <= 0) {
            return;
        }

        const [px, py] = global.get_pointer();
        if (px !== this._lastPointerX || py !== this._lastPointerY) {
            this._lastPointerX = px;
            this._lastPointerY = py;
            this._lastMoveUs = nowUs;
            this._rawMouseX = px;
            this._rawMouseY = py;
            if (!this._paused && this._isIdleState()) {
                const dx = px - this._catCenterX;
                const dy = py - this._catCenterY;
                if (Math.hypot(dx, dy) > WAKE_DISTANCE) {
                    this._wakeCat(dx);
                } else {
                    this._smoothMouseX = px;
                    this._smoothMouseY = py;
                }
            }
        }

        this._advanceSpriteTimers(dt);

        if (!this._paused) {
            if (this._isIdleState()) {
                this._advanceIdleState(dt);
            } else {
                this._advanceChasePhysics(dt);
            }
        }

        this._syncOverlay();

        const recentlyMoved = (nowUs - this._lastMoveUs) < 250000;
        const desiredMs = (!this._paused && (!this._isIdleState() || recentlyMoved))
            ? 8
            : (this._behaviorState === 'idle_sleep' ? 33 : 80);
        if (desiredMs !== this._currentIntervalMs) {
            this._scheduleTick(desiredMs);
        }
    }

    _advanceIdleState(dt) {
        const prev = this._behaviorState;
        this._idleSeconds += dt;
        if (this._behaviorState === 'idle_groom') {
            this._groomRemaining -= dt;
            if (this._groomRemaining <= 0) {
                this._behaviorState = 'idle_sit';
                this._groomCooldown = 4.5 + Math.random() * 3.0;
            }
        } else if (this._idleSeconds >= 12.0) {
            this._behaviorState = 'idle_sleep';
        } else if (this._idleSeconds >= 2.4) {
            this._behaviorState = 'idle_sit';
            this._groomCooldown -= dt;
            if (this._groomCooldown <= 0 && this._idleSeconds < 9.5) {
                this._behaviorState = 'idle_groom';
                this._groomRemaining = 1.45;
            }
        } else {
            this._behaviorState = 'idle_stand';
        }
        if (this._behaviorState !== prev) {
            this._frameAccum = 0;
            if (this._behaviorState === 'idle_sleep') {
                this._sleepZClock = 0;
            }
        }
    }

    _advanceChasePhysics(dt) {
        if (this._flipCooldown > 0) {
            this._flipCooldown = Math.max(0, this._flipCooldown - dt);
        }
        const mouseAlpha = Math.min(1.0, 38.0 * dt);
        this._smoothMouseX += (this._rawMouseX - this._smoothMouseX) * mouseAlpha;
        this._smoothMouseY += (this._rawMouseY - this._smoothMouseY) * mouseAlpha;

        const dx = this._smoothMouseX - this._catCenterX;
        const dy = this._smoothMouseY - this._catCenterY;
        const dist = Math.hypot(dx, dy);

        if (this._behaviorState === 'alert') {
            this._alertSeconds -= dt;
            this._vx *= Math.exp(-16.0 * dt);
            this._vy *= Math.exp(-16.0 * dt);
            if (Math.abs(dx) > 6) {
                this._facingLeft = dx < 0;
            }
            if (this._alertSeconds <= 0) {
                this._behaviorState = 'chasing';
            }
            return;
        }

        const goalDist = Math.max(0.0, dist - STOP_DISTANCE);
        let desiredVx = 0;
        let desiredVy = 0;
        if (dist > 0.5 && goalDist > 1.0) {
            let targetSpeed = 0;
            if (goalDist > 300.0) {
                targetSpeed = MAX_CHASE_SPEED;
            } else if (goalDist > 42.0) {
                targetSpeed = 160.0 + (goalDist - 42.0) * (MAX_CHASE_SPEED - 160.0) / 258.0;
            } else {
                targetSpeed = Math.max(MIN_CHASE_SPEED, goalDist * 3.8);
            }
            desiredVx = (dx / dist) * targetSpeed;
            desiredVy = (dy / dist) * targetSpeed;
        }

        const curSpeed = Math.hypot(this._vx, this._vy);
        const desSpeed = Math.hypot(desiredVx, desiredVy);
        const steerAlpha = Math.min(1.0, ((desSpeed > curSpeed) ? 11.5 : 15.5) * dt);

        this._vx += (desiredVx - this._vx) * steerAlpha;
        this._vy += (desiredVy - this._vy) * steerAlpha;
        this._catCenterX += this._vx * dt;
        this._catCenterY += this._vy * dt;

        const actualSpeed = Math.hypot(this._vx, this._vy);
        if (this._flipCooldown <= 0) {
            let wantLeft = this._facingLeft;
            if (this._vx < -28.0) {
                wantLeft = true;
            } else if (this._vx > 28.0) {
                wantLeft = false;
            }
            if (wantLeft !== this._facingLeft) {
                this._facingLeft = wantLeft;
                this._flipCooldown = 0.12;
            }
        }

        const stride = Math.max(1.3, actualSpeed / 125.0);
        this._walkPhase = (this._walkPhase + stride * dt) % 1.0;

        if (dist <= STOP_DISTANCE + 6.0 && actualSpeed < 32.0) {
            this._vx = 0;
            this._vy = 0;
            this._smoothMouseX = this._rawMouseX;
            this._smoothMouseY = this._rawMouseY;
            this._idleSeconds = 0;
            this._groomCooldown = 3.0 + Math.random() * 2.0;
            this._behaviorState = 'idle_stand';
            this._frameAccum = 0;
        }
    }

    _advanceSpriteTimers(dt) {
        this._frameAccum += dt;
        if (this._behaviorState === 'idle_stand') {
            while (this._frameAccum >= 0.34) {
                this._frameAccum -= 0.34;
                this._idleFrame = (this._idleFrame + 1) % 4;
            }
        } else if (this._behaviorState === 'idle_sit') {
            while (this._frameAccum >= 0.38) {
                this._frameAccum -= 0.38;
                this._sitFrame = (this._sitFrame + 1) % 4;
            }
        } else if (this._behaviorState === 'idle_groom') {
            while (this._frameAccum >= 0.26) {
                this._frameAccum -= 0.26;
                this._groomFrame = (this._groomFrame + 1) % 2;
            }
        } else if (this._behaviorState === 'idle_sleep') {
            while (this._frameAccum >= 0.95) {
                this._frameAccum -= 0.95;
                this._sleepFrame = (this._sleepFrame + 1) % 2;
            }
            this._sleepZClock = (this._sleepZClock + dt) % 1.9;
        }

        if (this._behaviorState === 'idle_stand' || this._behaviorState === 'idle_sit') {
            if (this._isBlinking) {
                this._blinkRemaining -= dt;
                if (this._blinkRemaining <= 0) {
                    this._isBlinking = false;
                }
            } else {
                this._blinkTimer -= dt;
                if (this._blinkTimer <= 0) {
                    this._isBlinking = true;
                    this._blinkRemaining = 0.15;
                    this._blinkTimer = 3.2 + Math.random() * 2.4;
                }
            }
        } else {
            this._isBlinking = false;
        }
    }

    _spriteFilePath() {
        const base = `${this._skinsDir}/${this._skin}`;
        if (this._behaviorState === 'chasing') {
            const idx = Math.floor(this._walkPhase * 8.0) % 8;
            return `${base}/mc_walk_${idx}@3x.png`;
        }
        if (this._behaviorState === 'alert') {
            return `${base}/mc_alert@3x.png`;
        }
        if (this._behaviorState === 'idle_sleep') {
            return `${base}/mc_sleep_${this._sleepFrame}@3x.png`;
        }
        if (this._behaviorState === 'idle_groom') {
            return `${base}/mc_sit_groom_${this._groomFrame}@3x.png`;
        }
        if (this._behaviorState === 'idle_sit') {
            return this._isBlinking
                ? `${base}/mc_sit_blink@3x.png`
                : `${base}/mc_sit_${this._sitFrame}@3x.png`;
        }
        return this._isBlinking
            ? `${base}/mc_blink@3x.png`
            : `${base}/mc_idle_${this._idleFrame}@3x.png`;
    }

    _syncOverlay() {
        if (!this._container || !this._cursorInitialized) {
            return;
        }
        const x = Math.round(this._catCenterX - SPRITE_W / 2);
        const y = Math.round(this._catCenterY - SPRITE_H * 0.56);
        this._container.set_position(x, y);

        const bounce = this._behaviorState === 'chasing'
            ? Math.round(-Math.abs(Math.sin(this._walkPhase * Math.PI * 2.0)) * 2.0)
            : 0;
        this._spriteActor.set_position(0, bounce);

        if (this._facingLeft !== this._lastFacingLeft) {
            this._spriteActor.scale_x = this._facingLeft ? 1 : -1;
            this._lastFacingLeft = this._facingLeft;
        }

        const shadowW = this._behaviorState === 'idle_sleep'
            ? 68
            : (this._behaviorState.startsWith('idle_sit') || this._behaviorState === 'idle_groom' ? 50 : 58);
        if (shadowW !== this._lastShadowW) {
            this._shadowActor.width = shadowW;
            this._shadowActor.set_position(Math.round((SPRITE_W - shadowW) / 2), SPRITE_H - 9);
            this._lastShadowW = shadowW;
        }

        const spritePath = this._spriteFilePath();
        if (spritePath !== this._lastSpriteUri) {
            this._lastSpriteUri = spritePath;
            this._spriteActor.style = `background-image: url("file://${spritePath}"); background-size: ${SPRITE_W}px ${SPRITE_H}px; background-repeat: no-repeat;`;
        }

        if (this._behaviorState === 'idle_sleep') {
            if (this._sleepZClock <= 1.5) {
                const prog = this._sleepZClock / 1.5;
                const inv = 1.0 - prog;
                const zy = Math.round(30 - 20 * (1.0 - inv * inv));
                const alpha = prog < 0.233
                    ? 0.75 * (prog / 0.233)
                    : 0.75 * (1.0 - (prog - 0.233) / (1.0 - 0.233));
                this._sleepLabel.visible = true;
                this._sleepLabel.opacity = Math.round(alpha * 255);
                this._sleepLabel.set_position(this._facingLeft ? 14 : SPRITE_W - 24, zy);
            } else {
                this._sleepLabel.visible = false;
            }
        } else {
            this._sleepLabel.visible = false;
        }
    }
}
