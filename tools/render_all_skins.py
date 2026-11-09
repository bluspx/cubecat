#!/usr/bin/env python3
"""
Pre-render all 11 official Minecraft cat skins from the poster:
jellie, british_shorthair, black, all_black, calico, persian, ragdoll, red, siamese, tabby, white
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_minecraft_cat_model import FRAMES, render_mc_cat_frame

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKINS_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_skins")
RENDERED_BASE = os.path.join(SKINS_DIR, "rendered")
MC_CAT_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_cat")

SKIN_NAMES = [
    "jellie",
    "british_shorthair",
    "black",
    "all_black",
    "calico",
    "persian",
    "ragdoll",
    "red",
    "siamese",
    "tabby",
    "white"
]

def render_all():
    for name in SKIN_NAMES:
        skin_file = os.path.join(SKINS_DIR, f"{name}.png")
        if not os.path.exists(skin_file):
            print(f"Skipping {name}, file not found")
            continue

        out_skin_dir = os.path.join(RENDERED_BASE, name)
        os.makedirs(out_skin_dir, exist_ok=True)

        for f in FRAMES:
            target_file = os.path.join(out_skin_dir, f"mc_{f}@3x.png")
            render_mc_cat_frame(skin_file, target_file, state=f)

        print(f"✓ Rendered all frames for {name}")

        # If jellie, also copy to mc_cat as default
        if name == "jellie":
            os.makedirs(MC_CAT_DIR, exist_ok=True)
            for f in FRAMES:
                src = os.path.join(out_skin_dir, f"mc_{f}@3x.png")
                dst = os.path.join(MC_CAT_DIR, f"mc_{f}@3x.png")
                with open(src, "rb") as rf, open(dst, "wb") as wf:
                    wf.write(rf.read())
            print("✓ Updated mc_cat default to Jellie (3D isometric)")

if __name__ == "__main__":
    render_all()
