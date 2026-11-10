#!/usr/bin/env python3
"""
Minecraft Cat Desktop Companion Daemon for Hyprland / Wayland
Tracks global cursor position via Hyprland's UNIX socket.
"""

import argparse
import glob
import json
import os
import signal
import socket
import sys
import time

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDERED_SKINS_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_skins", "rendered")
DEFAULT_SKIN = "jellie"
XDG_RUNTIME = os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}")

running = True


def emit(payload):
    sys.stdout.write(json.dumps(payload) + "\n")
    sys.stdout.flush()


def find_hypr_socket():
    sig = os.environ.get("HYPRLAND_INSTANCE_SIGNATURE", "")
    if sig:
        candidate = os.path.join(XDG_RUNTIME, "hypr", sig, ".socket.sock")
        if os.path.exists(candidate):
            return candidate
    matches = sorted(glob.glob(os.path.join(XDG_RUNTIME, "hypr", "*", ".socket.sock")))
    return matches[0] if matches else ""


HYPR_SOCK = find_hypr_socket()


def query_hypr_cursor():
    global HYPR_SOCK
    if not HYPR_SOCK or not os.path.exists(HYPR_SOCK):
        HYPR_SOCK = find_hypr_socket()
        if not HYPR_SOCK:
            return None
    try:
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.settimeout(0.05)
        s.connect(HYPR_SOCK)
        s.sendall(b"cursorpos")
        data = s.recv(128).decode("utf-8").strip()
        s.close()
        parts = data.split(",")
        if len(parts) == 2:
            return int(parts[0].strip()), int(parts[1].strip())
    except Exception:
        pass
    return None


def shutdown_handler(_sig, _frame):
    global running
    running = False
    sys.exit(0)


def main():
    parser = argparse.ArgumentParser(description="Minecraft Cat cursor follower daemon")
    parser.add_argument("--skin", default=DEFAULT_SKIN, help="Initial skin name")
    args = parser.parse_args()

    signal.signal(signal.SIGINT, shutdown_handler)
    signal.signal(signal.SIGTERM, shutdown_handler)

    emit({"type": "skin", "name": args.skin, "dir": os.path.join(RENDERED_SKINS_DIR, args.skin)})
    pos = query_hypr_cursor()
    if pos is not None:
        emit({"type": "init_cursor", "x": pos[0], "y": pos[1]})

    last_x, last_y = None, None
    while running:
        pos = query_hypr_cursor()
        if pos is not None:
            x, y = pos
            if x != last_x or y != last_y:
                last_x, last_y = x, y
                emit({"type": "cursor", "x": x, "y": y})
        time.sleep(0.008)


if __name__ == "__main__":
    main()
