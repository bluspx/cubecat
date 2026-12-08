#!/usr/bin/env python3
"""
Minecraft Cat Desktop Companion Daemon for Hyprland / Wayland
Tracks global cursor position at ~120Hz via Hyprland's UNIX socket
and exposes a local IPC socket for manual skin selection.
"""

import argparse
import glob
import json
import os
import signal
import socket
import sys
import threading
import time

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDERED_SKINS_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_skins", "rendered")
DEFAULT_SKIN = "jellie"

XDG_RUNTIME = os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")
XDG_CONFIG = os.environ.get("XDG_CONFIG_HOME", os.path.expanduser("~/.config"))
CONFIG_DIR = os.path.join(XDG_CONFIG, "minecraft-cat")
CONFIG_PATH = os.path.join(CONFIG_DIR, "config.json")
IPC_SOCK_PATH = os.path.join(XDG_RUNTIME, "minecraft-cat.sock")

stop_event = threading.Event()
_emit_lock = threading.Lock()
current_skin = DEFAULT_SKIN


def log(msg):
    sys.stderr.write(f"[MinecraftCat] {msg}\n")
    sys.stderr.flush()


def emit(payload):
    """Emit newline-delimited JSON event to stdout for Quickshell SplitParser."""
    line = json.dumps(payload) + "\n"
    with _emit_lock:
        try:
            sys.stdout.write(line)
            sys.stdout.flush()
        except (BrokenPipeError, OSError):
            stop_event.set()


def find_hypr_socket():
    sig = os.environ.get("HYPRLAND_INSTANCE_SIGNATURE", "")
    if sig:
        candidate = os.path.join(XDG_RUNTIME, "hypr", sig, ".socket.sock")
        if os.path.exists(candidate):
            return candidate
    matches = sorted(glob.glob(os.path.join(XDG_RUNTIME, "hypr", "*", ".socket.sock")))
    return matches[0] if matches else ""


HYPR_SOCK = find_hypr_socket()


def list_available_skins():
    if not os.path.isdir(RENDERED_SKINS_DIR):
        return []
    skins = []
    for entry in sorted(os.listdir(RENDERED_SKINS_DIR)):
        full = os.path.join(RENDERED_SKINS_DIR, entry)
        if os.path.isdir(full) and os.path.exists(os.path.join(full, "mc_idle_0@3x.png")):
            skins.append(entry)
    return skins


def load_saved_skin():
    try:
        if os.path.exists(CONFIG_PATH):
            with open(CONFIG_PATH, "r", encoding="utf-8") as f:
                data = json.load(f)
            skin = str(data.get("skin", "")).strip()
            if skin and skin in list_available_skins():
                return skin
    except Exception as exc:
        log(f"Failed to read config: {exc}")
    return DEFAULT_SKIN


def save_skin(skin_name):
    try:
        os.makedirs(CONFIG_DIR, exist_ok=True)
        with open(CONFIG_PATH, "w", encoding="utf-8") as f:
            json.dump({"skin": skin_name}, f, indent=2)
    except Exception as exc:
        log(f"Failed to save config: {exc}")


def apply_skin(skin_name, persist=True):
    global current_skin
    available = list_available_skins()
    if skin_name not in available:
        return False, f"Unknown skin '{skin_name}'. Available: {', '.join(available)}"

    skin_dir = os.path.join(RENDERED_SKINS_DIR, skin_name)
    current_skin = skin_name
    if persist:
        save_skin(skin_name)
    emit({"type": "skin", "name": skin_name, "dir": skin_dir})
    return True, skin_dir


def query_hypr_cursor():
    global HYPR_SOCK
    if not HYPR_SOCK or not os.path.exists(HYPR_SOCK):
        HYPR_SOCK = find_hypr_socket()
        if not HYPR_SOCK:
            return None
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
            s.settimeout(0.05)
            s.connect(HYPR_SOCK)
            s.sendall(b"cursorpos")
            data = s.recv(128).decode("utf-8").strip()
        parts = data.split(",")
        if len(parts) == 2:
            return int(parts[0].strip()), int(parts[1].strip())
    except Exception:
        pass
    return None


def cursor_tracking_thread():
    active_interval = 0.008  # ~125Hz while cursor is active
    idle_interval = 0.025    # ~40Hz when cursor is stationary to save Hyprland IPC wakeups
    last_x, last_y = None, None
    last_move_time = time.monotonic()

    while not stop_event.is_set():
        tick_start = time.monotonic()
        pos = query_hypr_cursor()
        if pos is not None:
            x, y = pos
            if x != last_x or y != last_y:
                last_x, last_y = x, y
                last_move_time = tick_start
                emit({"type": "cursor", "x": x, "y": y})

        target_interval = active_interval if (tick_start - last_move_time) < 0.25 else idle_interval
        elapsed = time.monotonic() - tick_start
        wait_time = max(0.001, target_interval - elapsed)
        stop_event.wait(wait_time)


def handle_ipc_client(conn):
    with conn:
        try:
            conn.settimeout(2.0)
            raw = conn.recv(4096).decode("utf-8")
            if not raw:
                return
            req = json.loads(raw)
            cmd = str(req.get("cmd", "")).lower()

            if cmd == "skin":
                skin_name = str(req.get("name", "")).strip().lower()
                ok, info = apply_skin(skin_name, persist=True)
                res = {"status": "ok", "skin": skin_name, "dir": info} if ok else {"status": "error", "error": info}
            elif cmd == "skins":
                res = {
                    "status": "ok",
                    "current": current_skin,
                    "available": list_available_skins(),
                }
            elif cmd == "ping":
                res = {"status": "pong", "skin": current_skin}
            else:
                res = {"status": "error", "error": f"Unknown command: {cmd}"}

            conn.sendall(json.dumps(res).encode("utf-8"))
        except json.JSONDecodeError:
            try:
                conn.sendall(json.dumps({"status": "error", "error": "Invalid JSON"}).encode("utf-8"))
            except OSError:
                pass
        except Exception as exc:
            log(f"IPC error: {exc}")


def cleanup_ipc_socket():
    if os.path.exists(IPC_SOCK_PATH):
        try:
            os.remove(IPC_SOCK_PATH)
        except OSError:
            pass


def ipc_server_thread():
    cleanup_ipc_socket()

    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as server:
        server.bind(IPC_SOCK_PATH)
        try:
            os.chmod(IPC_SOCK_PATH, 0o600)
        except OSError:
            pass
        server.listen(5)
        server.settimeout(0.5)
        log(f"IPC server listening on {IPC_SOCK_PATH}")

        while not stop_event.is_set():
            try:
                conn, _ = server.accept()
                threading.Thread(target=handle_ipc_client, args=(conn,), daemon=True).start()
            except socket.timeout:
                continue
            except Exception as exc:
                if not stop_event.is_set():
                    log(f"IPC accept error: {exc}")
                break

    cleanup_ipc_socket()


def shutdown_handler(_sig, _frame):
    stop_event.set()


def main():
    parser = argparse.ArgumentParser(description="Minecraft Cat cursor follower daemon")
    parser.add_argument("--skin", help="Start with a specific skin name (and remember it)")
    args = parser.parse_args()

    signal.signal(signal.SIGINT, shutdown_handler)
    signal.signal(signal.SIGTERM, shutdown_handler)

    initial_skin = load_saved_skin()
    if args.skin:
        requested = args.skin.strip().lower()
        if requested in list_available_skins():
            initial_skin = requested
            save_skin(initial_skin)
        else:
            log(f"Requested skin '{requested}' not found, using '{initial_skin}'")

    # Emit initial skin and initial cursor position immediately so there is no spawn jump
    apply_skin(initial_skin, persist=False)
    pos = query_hypr_cursor()
    if pos is not None:
        emit({"type": "init_cursor", "x": pos[0], "y": pos[1]})

    cursor_thread = threading.Thread(target=cursor_tracking_thread, daemon=True)
    ipc_thread = threading.Thread(target=ipc_server_thread, daemon=True)
    cursor_thread.start()
    ipc_thread.start()

    try:
        while not stop_event.wait(0.5):
            pass
    finally:
        stop_event.set()
        ipc_thread.join(timeout=1.0)
        cleanup_ipc_socket()


if __name__ == "__main__":
    main()
