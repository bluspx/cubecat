#!/usr/bin/env python3
"""
Quad-Face 3D Minecraft Cat Isometric Renderer
Renders each box face with its true texture mapping, exact normals,
backface culling, depth buffering, and smooth animation poses.
"""

import os
import sys
import math
from PIL import Image


def rot_x(rad):
    c, s = math.cos(rad), math.sin(rad)
    return [[1, 0, 0], [0, c, -s], [0, s, c]]


def rot_y(rad):
    c, s = math.cos(rad), math.sin(rad)
    return [[c, 0, s], [0, 1, 0], [-s, 0, c]]


def rot_z(rad):
    c, s = math.cos(rad), math.sin(rad)
    return [[c, -s, 0], [s, c, 0], [0, 0, 1]]


def mat_mul(A, B):
    return [
        [sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)]
        for i in range(3)
    ]


def mat_vec(M, v):
    return [
        M[0][0] * v[0] + M[0][1] * v[1] + M[0][2] * v[2],
        M[1][0] * v[0] + M[1][1] * v[1] + M[1][2] * v[2],
        M[2][0] * v[0] + M[2][1] * v[1] + M[2][2] * v[2],
    ]


FRAMES = (
    ["idle_0", "idle_1", "idle_2", "idle_3", "blink", "alert"]
    + [f"walk_{i}" for i in range(8)]
    + ["sit_0", "sit_1", "sit_2", "sit_3", "sit_blink", "sit_groom_0", "sit_groom_1"]
    + ["sleep_0", "sleep_1"]
    + ["point"]
)


def render_mc_cat_frame(
    skin_path,
    output_path,
    state="idle_0",
    yaw_deg=135,
    pitch_deg=22,
    scale=4.35,
    add_collar=True,
    add_outline=True,
    target_size=(116, 104),
):
    tex = Image.open(skin_path).convert("RGBA")
    tex_w, tex_h = tex.size

    # Optionally overlay red collar
    if add_collar:
        collar_path = os.path.join(os.path.dirname(skin_path), "cat_collar.png")
        if os.path.exists(collar_path):
            col_img = Image.open(collar_path).convert("RGBA")
            alpha_mask = col_img.getchannel("A").point(lambda a: 255 if a > 0 else 0)
            red_fill = Image.new("RGBA", col_img.size, (220, 38, 38, 255))
            tinted_col = Image.composite(red_fill, Image.new("RGBA", col_img.size, (0, 0, 0, 0)), alpha_mask)
            tex = Image.alpha_composite(tex, tinted_col)

    tex_px = tex.load()

    # Closed eyes for blink, sleep, and grooming
    eyes_closed = state in ("blink", "sit_blink", "sleep_0", "sleep_1", "sit_groom_1")
    if eyes_closed:
        fur_col = tex_px[7, 5]
        for ey in (6, 7):
            for ex in (5, 6, 8, 9):
                tex_px[ex, ey] = fur_col

    img_w, img_h = 180, 160
    color_buf = [[(0, 0, 0, 0)] * img_w for _ in range(img_h)]
    depth_buf = [[-1e9] * img_w for _ in range(img_h)]

    R_cam = mat_mul(rot_x(math.radians(pitch_deg)), rot_y(math.radians(yaw_deg)))

    surfaces = []  # (pos3d, color, depth_offset)

    def add_box(origin, size, uv, rot_mat=None, pivot=None, extra_offset=None):
        ox, oy, oz = origin
        sx, sy, sz = [int(v) for v in size]
        u, v = uv

        def apply_xform(p):
            if rot_mat and pivot:
                diff = [p[i] - pivot[i] for i in range(3)]
                rot_p = mat_vec(rot_mat, diff)
                p = [rot_p[i] + pivot[i] for i in range(3)]
            if extra_offset:
                p = [p[i] + extra_offset[i] for i in range(3)]
            return p

        # 1. TOP face (+Y): normal (0, 1, 0)
        top_n = mat_vec(rot_mat, [0, 1, 0]) if rot_mat else [0, 1, 0]
        if mat_vec(R_cam, top_n)[2] > -0.01:
            for ix in range(sx):
                for iz in range(sz):
                    tx_u = (u + sz + ix) % tex_w
                    tx_v = (v + iz) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox + ix + 0.5, oy + sy, oz + iz + 0.5])
                        shade = 1.15
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.05))

        # 2. FRONT face (-Z): normal (0, 0, -1)
        front_n = mat_vec(rot_mat, [0, 0, -1]) if rot_mat else [0, 0, -1]
        if mat_vec(R_cam, front_n)[2] > -0.01:
            for ix in range(sx):
                for iy in range(sy):
                    tx_u = (u + sz + ix) % tex_w
                    tx_v = (v + sz + (sy - 1 - iy)) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox + ix + 0.5, oy + iy + 0.5, oz])
                        shade = 1.00
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.05))

        # 3. RIGHT face (-X): normal (-1, 0, 0)
        right_n = mat_vec(rot_mat, [-1, 0, 0]) if rot_mat else [-1, 0, 0]
        if mat_vec(R_cam, right_n)[2] > -0.01:
            for iz in range(sz):
                for iy in range(sy):
                    tx_u = (u + iz) % tex_w
                    tx_v = (v + sz + (sy - 1 - iy)) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox, oy + iy + 0.5, oz + iz + 0.5])
                        shade = 0.82
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.05))

        # 4. LEFT face (+X): normal (1, 0, 0)
        left_n = mat_vec(rot_mat, [1, 0, 0]) if rot_mat else [1, 0, 0]
        if mat_vec(R_cam, left_n)[2] > -0.01:
            for iz in range(sz):
                for iy in range(sy):
                    tx_u = (u + sz + sx + (sz - 1 - iz)) % tex_w
                    tx_v = (v + sz + (sy - 1 - iy)) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox + sx, oy + iy + 0.5, oz + iz + 0.5])
                        shade = 0.88
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.05))

        # 5. BOTTOM face (-Y): normal (0, -1, 0)
        bot_n = mat_vec(rot_mat, [0, -1, 0]) if rot_mat else [0, -1, 0]
        if mat_vec(R_cam, bot_n)[2] > -0.01:
            for ix in range(sx):
                for iz in range(sz):
                    tx_u = (u + sz + sx + ix) % tex_w
                    tx_v = (v + iz) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox + ix + 0.5, oy, oz + iz + 0.5])
                        shade = 0.70
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.0))

        # 6. BACK face (+Z): normal (0, 0, 1)
        back_n = mat_vec(rot_mat, [0, 0, 1]) if rot_mat else [0, 0, 1]
        if mat_vec(R_cam, back_n)[2] > -0.01:
            for ix in range(sx):
                for iy in range(sy):
                    tx_u = (u + sz + sx + sz + (sx - 1 - ix)) % tex_w
                    tx_v = (v + sz + (sy - 1 - iy)) % tex_h
                    col = tex_px[tx_u, tx_v]
                    if col[3] > 0:
                        p = apply_xform([ox + ix + 0.5, oy + iy + 0.5, oz + sz])
                        shade = 0.75
                        surfaces.append((p, (min(255, int(col[0] * shade)), min(255, int(col[1] * shade)), min(255, int(col[2] * shade)), col[3]), 0.0))

    is_sitting = state.startswith("sit")
    is_sleeping = state.startswith("sleep")

    if is_sitting:
        # Authentic Minecraft sitting cat pose
        # Torso pitched up around rear hip, kept slightly back so front legs frame the chest
        R_body_base = rot_x(math.radians(-90))
        sit_pitch = math.radians(42)
        R_body = mat_mul(rot_x(sit_pitch), R_body_base)
        add_box([-2, -1, -2], [4, 16, 6], [20, 0], R_body, [0, 3.0, 5.5], extra_offset=[0, 1.4, 2.2])

        # Head positioned high above chest
        head_offset = [0, 4.2, 4.4]
        R_head = None
        head_pivot = [0, 9.0, -9.5]
        if state == "sit_groom_0":
            R_head = mat_mul(rot_y(math.radians(-6)), rot_x(math.radians(-8)))
        elif state == "sit_groom_1":
            R_head = mat_mul(rot_y(math.radians(-10)), rot_x(math.radians(-13)))

        add_box([-2.5, 7, -12], [5, 4, 5], [0, 0], R_head, head_pivot, extra_offset=head_offset)
        add_box([-1.5, 7.02, -13.05], [3, 2, 2], [0, 24], R_head, head_pivot, extra_offset=head_offset)
        add_box([-2, 11, -9], [1, 1, 2], [0, 10], R_head, head_pivot, extra_offset=head_offset)
        add_box([1, 11, -9], [1, 1, 2], [6, 10], R_head, head_pivot, extra_offset=head_offset)

        # Front legs planted firmly in front of chest (or right paw lifted for grooming)
        leg_fL_angle = -6
        leg_fR_angle = -6
        R_fL = rot_x(math.radians(leg_fL_angle))
        if state == "sit_groom_0":
            R_fR = mat_mul(rot_z(math.radians(10)), rot_x(math.radians(64)))
        elif state == "sit_groom_1":
            R_fR = mat_mul(rot_z(math.radians(14)), rot_x(math.radians(86)))
        else:
            R_fR = rot_x(math.radians(leg_fR_angle))

        add_box([0.2, 0, -5.0], [2, 10, 2], [40, 0], R_fL, [1.2, 9, -5.0])
        add_box([-2.2, 0, -5.0], [2, 10, 2], [40, 0], R_fR, [-1.2, 9, -5.0])

        # Back legs tucked forward horizontally on the ground
        R_b_sit = rot_x(math.radians(84))
        add_box([0.3, 0, 5.5], [2, 6, 2], [8, 13], R_b_sit, [1.3, 1.5, 5.5], extra_offset=[0, 0.4, 0.4])
        add_box([-2.3, 0, 5.5], [2, 6, 2], [8, 13], R_b_sit, [-1.3, 1.5, 5.5], extra_offset=[0, 0.4, 0.4])

        # Tail curling up behind the seated rump so sway is clearly visible
        sit_tail_map = {
            "sit_0": -12,
            "sit_1": 0,
            "sit_2": 12,
            "sit_3": 0,
            "sit_blink": 0,
            "sit_groom_0": 6,
            "sit_groom_1": 10,
        }
        tail_wag = sit_tail_map.get(state, 0)
        t1_pivot = [0, 2.2, 8.2]
        R_t1 = mat_mul(rot_y(math.radians(tail_wag)), rot_x(math.radians(-52)))
        add_box([-0.5, 2.2, 8.2], [1, 6, 1], [0, 15], R_t1, t1_pivot)

        t1_tip = mat_vec(R_t1, [0, 6, 0])
        t2_pivot = [t1_pivot[0] + t1_tip[0], t1_pivot[1] + t1_tip[1], t1_pivot[2] + t1_tip[2]]
        R_t2 = mat_mul(rot_y(math.radians(tail_wag * 1.5)), rot_x(math.radians(-22)))
        add_box([-0.5, t2_pivot[1], t2_pivot[2]], [1, 6, 1], [4, 15], R_t2, t2_pivot)

    elif is_sleeping:
        # Curled-down / lying sleep pose with gentle breathing
        breath = 0.35 if state == "sleep_1" else 0.0
        body_pivot = [0, 7, 1]
        R_body = rot_x(math.radians(-90))
        add_box([-2, -1, -2], [4, 16, 6], [20, 0], R_body, body_pivot, extra_offset=[0, -3.5 + breath * 0.6, 0])

        # Head lowered onto front paws (slightly forward to avoid collar clipping)
        head_offset = [0, -5.0 + breath, -0.7]
        R_head = mat_mul(rot_y(math.radians(8)), rot_x(math.radians(-8)))
        head_pivot = [0, 9.0, -9.5]
        add_box([-2.5, 7, -12], [5, 4, 5], [0, 0], R_head, head_pivot, extra_offset=head_offset)
        add_box([-1.5, 7.02, -13.05], [3, 2, 2], [0, 24], R_head, head_pivot, extra_offset=head_offset)
        add_box([-2, 11, -9], [1, 1, 2], [0, 10], R_head, head_pivot, extra_offset=head_offset)
        add_box([1, 11, -9], [1, 1, 2], [6, 10], R_head, head_pivot, extra_offset=head_offset)

        # Front paws stretched forward flat on ground peeking out beneath chin
        R_f_sleep = rot_x(math.radians(88))
        add_box([0.2, 0, -5], [2, 10, 2], [40, 0], R_f_sleep, [1.2, 1.0, -5], extra_offset=[0, 0.2, -1.8])
        add_box([-2.2, 0, -5], [2, 10, 2], [40, 0], R_f_sleep, [-1.2, 1.0, -5], extra_offset=[0, 0.2, -1.8])

        # Back legs tucked flat along ground
        R_b_sleep = rot_x(math.radians(-85))
        add_box([0.3, 0, 6], [2, 6, 2], [8, 13], R_b_sleep, [1.3, 1.2, 6], extra_offset=[0, 0.2, 0])
        add_box([-2.3, 0, 6], [2, 6, 2], [8, 13], R_b_sleep, [-1.3, 1.2, 6], extra_offset=[0, 0.2, 0])

        # Tail curled gently out beside body on the ground
        tail_curl = 52 if state == "sleep_1" else 42
        t1_pivot = [0, 2.2, 7.8]
        R_t1 = mat_mul(rot_y(math.radians(tail_curl)), rot_x(math.radians(-78)))
        add_box([-0.5, 2.2, 7.8], [1, 6, 1], [0, 15], R_t1, t1_pivot)

        t1_tip = mat_vec(R_t1, [0, 6, 0])
        t2_pivot = [t1_pivot[0] + t1_tip[0], t1_pivot[1] + t1_tip[1], t1_pivot[2] + t1_tip[2]]
        R_t2 = mat_mul(rot_y(math.radians(tail_curl + 36)), rot_x(math.radians(-84)))
        add_box([-0.5, t2_pivot[1], t2_pivot[2]], [1, 6, 1], [4, 15], R_t2, t2_pivot)

    else:
        # Standing, walking, alert, blinking, pointing
        body_bob = 0.0
        head_bob = 0.0
        tail_wag = 0.0
        tail_pitch_1 = -42
        tail_pitch_2 = -85

        leg_fL_angle = 0.0
        leg_fR_angle = 0.0
        leg_bL_angle = 0.0
        leg_bR_angle = 0.0

        if state.startswith("walk_"):
            idx = int(state.split("_")[1])
            # Smooth 8-frame sinusoidal gait cycle
            phase = (idx / 8.0) * 2.0 * math.pi
            swing = math.sin(phase) * 23.0
            leg_fL_angle = swing
            leg_bR_angle = swing * 0.9
            leg_fR_angle = -swing
            leg_bL_angle = -swing * 0.9
            body_bob = math.cos(2.0 * phase) * 0.22
            head_bob = math.cos(2.0 * phase) * 0.25
            tail_wag = math.sin(phase) * 11.0
        elif state in ("idle_0", "idle_1", "idle_2", "idle_3"):
            idx = int(state.split("_")[1])
            wag_cycle = [-10.0, 0.0, 10.0, 0.0]
            breath_cycle = [0.0, 0.15, 0.25, 0.15]
            tail_wag = wag_cycle[idx % 4]
            body_bob = breath_cycle[idx % 4]
            head_bob = breath_cycle[idx % 4]
        elif state == "alert":
            head_bob = 0.7
            tail_pitch_1 = -14
            tail_pitch_2 = -22
        elif state == "point":
            leg_fL_angle = 75.0

        # 1. Body (horizontal)
        body_pivot = [0, 7, 1]
        R_body = rot_x(math.radians(-90))
        add_box([-2, -1, -2], [4, 16, 6], [20, 0], R_body, body_pivot, extra_offset=[0, body_bob, 0])

        # 2. Head & Snout & Ears
        head_offset = [0, head_bob, 0]
        add_box([-2.5, 7, -12], [5, 4, 5], [0, 0], extra_offset=head_offset)
        add_box([-1.5, 7.02, -13.05], [3, 2, 2], [0, 24], extra_offset=head_offset)
        add_box([-2, 11, -9], [1, 1, 2], [0, 10], extra_offset=head_offset)
        add_box([1, 11, -9], [1, 1, 2], [6, 10], extra_offset=head_offset)

        # 3. Legs
        R_fL = rot_x(math.radians(leg_fL_angle))
        R_fR = rot_x(math.radians(leg_fR_angle))
        R_bL = rot_x(math.radians(leg_bL_angle))
        R_bR = rot_x(math.radians(leg_bR_angle))

        add_box([0.2, 0, -5], [2, 10, 2], [40, 0], R_fL, [1.2, 9, -5])
        add_box([-2.2, 0, -5], [2, 10, 2], [40, 0], R_fR, [-1.2, 9, -5])
        add_box([0.1, 0, 6], [2, 6, 2], [8, 13], R_bL, [1.1, 6, 6])
        add_box([-2.1, 0, 6], [2, 6, 2], [8, 13], R_bR, [-1.1, 6, 6])

        # 4. Tail: Connected 2-segment Minecraft kinked tail
        t1_pivot = [0, 9 + body_bob, 6]
        R_t1 = mat_mul(rot_y(math.radians(tail_wag)), rot_x(math.radians(tail_pitch_1)))
        add_box([-0.5, 9 + body_bob, 6], [1, 6, 1], [0, 15], R_t1, t1_pivot)

        t1_tip = mat_vec(R_t1, [0, 6, 0])
        t2_pivot = [t1_pivot[0] + t1_tip[0], t1_pivot[1] + t1_tip[1], t1_pivot[2] + t1_tip[2]]
        R_t2 = mat_mul(rot_y(math.radians(tail_wag * 1.6)), rot_x(math.radians(tail_pitch_2)))
        add_box([-0.5, t2_pivot[1], t2_pivot[2]], [1, 6, 1], [4, 15], R_t2, t2_pivot)

    # 5. Project surfaces to fixed canvas coordinates (no per-frame autocrop drift!)
    center_offset = [0, -5, 0]
    cx, cy = img_w // 2, img_h // 2 + 12

    for p, col, depth_boost in surfaces:
        rel = [p[i] + center_offset[i] for i in range(3)]
        cam_p = mat_vec(R_cam, rel)
        sx = int(cam_p[0] * scale + cx)
        sy = int(-cam_p[1] * scale + cy)
        depth = cam_p[2] + depth_boost

        psize = int(scale * 0.95)
        for dx in range(psize):
            for dy in range(psize):
                px, py = sx + dx, sy + dy
                if 0 <= px < img_w and 0 <= py < img_h:
                    if depth > depth_buf[py][px]:
                        depth_buf[py][px] = depth
                        color_buf[py][px] = col

    out_img = Image.new("RGBA", (img_w, img_h), (0, 0, 0, 0))
    out_px = out_img.load()
    for y in range(img_h):
        row = color_buf[y]
        for x in range(img_w):
            c = row[x]
            if c[3] > 0:
                out_px[x, y] = c

    # Optional 1px pixel art outline
    if add_outline:
        outlined = Image.new("RGBA", (img_w, img_h), (0, 0, 0, 0))
        outlined_px = outlined.load()
        border_col = (24, 26, 36, 230)
        for y in range(img_h):
            row = color_buf[y]
            for x in range(img_w):
                if row[x][3] > 0:
                    outlined_px[x, y] = row[x]
                else:
                    has_solid_neighbor = False
                    for ny in (y - 1, y, y + 1):
                        if 0 <= ny < img_h:
                            nrow = color_buf[ny]
                            for nx in (x - 1, x, x + 1):
                                if 0 <= nx < img_w and nrow[nx][3] > 0:
                                    has_solid_neighbor = True
                                    break
                        if has_solid_neighbor:
                            break
                    if has_solid_neighbor:
                        outlined_px[x, y] = border_col
        out_img = outlined

    # Fixed-anchor crop centered on world origin so feet never jump across frames
    tw, th = target_size
    crop_x0 = (img_w - tw) // 2
    crop_y0 = (img_h - th) // 2 - 4
    final_img = out_img.crop((crop_x0, crop_y0, crop_x0 + tw, crop_y0 + th))
    final_img.save(output_path)


def render_all_skin_frames(skin_name, skin_file, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    for f in FRAMES:
        out_file = os.path.join(out_dir, f"mc_{f}@3x.png")
        render_mc_cat_frame(skin_file, out_file, state=f)
    print(f"Rendered all {len(FRAMES)} frames for skin: {skin_name}")


if __name__ == "__main__":
    PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    SKINS_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_skins")
    OUT_DIR = os.path.join(PROJECT_ROOT, "assets", "mc_cat")

    target_skin = sys.argv[1] if len(sys.argv) > 1 else "jellie"
    skin_file = os.path.join(SKINS_DIR, f"{target_skin}.png")

    if not os.path.exists(skin_file):
        print(f"Skin {target_skin} not found in {SKINS_DIR}")
        sys.exit(1)

    render_all_skin_frames(target_skin, skin_file, OUT_DIR)
