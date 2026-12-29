#!/usr/bin/env python3
"""
High-Craft Supersampled Icon Texture Atlas Generator for GLIMMERDEEP (v0.0)
Generates 2048x1280 RGBA8 atlas (8x5 grid of 256x256 cells, supersampled from 512x512).
  Cells  0..17 : 18 Ori/Silksong/Nine-Sols Luminous Active Skill Medallion Icons
  Cells 18..33 : 16 Nine-Sols Carved Translucent Octagonal Spirit Jade Medallions
  Cell  37     : Ornate Engraved Padlock Seal
Uses distance-transform 3D bevel shading, Sobel relief normals, tapered Bezier strokes,
and multi-pass Gaussian bloom for genuine illustrated indie-game quality.
"""

import math
import os
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter, shift as ndi_shift, sobel

CELL_OUT = 256
S = 512  # Supersampled working canvas per icon (2x Lanczos downscale!)
COLS, ROWS = 8, 5
CX, CY = S * 0.5, S * 0.5


def new_canvas():
    return np.zeros((S, S, 4), dtype=np.float32)


def alpha_over(dst: np.ndarray, src: np.ndarray) -> np.ndarray:
    """Standard straight-alpha Porter-Duff over composite (float32 0..1)."""
    sa = src[..., 3:4]
    da = dst[..., 3:4]
    out_a = sa + da * (1.0 - sa)
    safe = np.maximum(out_a, 1e-6)
    out_rgb = (src[..., :3] * sa + dst[..., :3] * da * (1.0 - sa)) / safe
    return np.concatenate([np.clip(out_rgb, 0.0, 1.0), np.clip(out_a, 0.0, 1.0)], axis=-1)


def add_glow(dst: np.ndarray, mask: np.ndarray, color, sigma: float = 22.0, strength: float = 0.85) -> np.ndarray:
    """Soft additive bioluminescent bloom around any scalar 0..1 mask."""
    blurred = gaussian_filter(mask.astype(np.float32), sigma=sigma)
    mx = float(blurred.max())
    if mx > 1e-5:
        blurred = blurred / mx
    g_a = np.clip(blurred * strength, 0.0, 1.0)
    layer = np.zeros((S, S, 4), dtype=np.float32)
    layer[..., 0] = color[0]
    layer[..., 1] = color[1]
    layer[..., 2] = color[2]
    layer[..., 3] = g_a
    # Additive brighten where dst already exists, plus soft halo over transparent
    out = alpha_over(dst, layer)
    # Also boost RGB softly
    boost = g_a[..., None] * 0.45
    out[..., :3] = np.clip(out[..., :3] + np.array(color, dtype=np.float32) * boost, 0.0, 1.0)
    return out


def shade_metallic_mask(mask: np.ndarray, col_top, col_bot, col_spec=(1.0, 0.99, 0.96),
                        bevel_px: float = 16.0, light_dir=(-0.65, -0.76), outline_col=None, outline_px: float = 3.0) -> np.ndarray:
    """Turns a crisp 0..1 silhouette mask into a 3D beveled metallic/luminous illustration."""
    m = np.clip(mask.astype(np.float32), 0.0, 1.0)
    binary = m > 0.35
    if not np.any(binary):
        return new_canvas()

    dist = distance_transform_edt(binary).astype(np.float32)
    height = np.clip(dist / max(bevel_px, 1.0), 0.0, 1.0)
    # Smooth dome bevel profile
    height = np.sin(height * (math.pi * 0.5))
    height_s = gaussian_filter(height, sigma=1.6)

    gx = sobel(height_s, axis=1)
    gy = sobel(height_s, axis=0)
    norm_len = np.sqrt(gx * gx + gy * gy + 0.55 * 0.55)
    nx = -gx / norm_len
    ny = -gy / norm_len
    nz = 0.55 / norm_len

    lx, ly = light_dir
    lz = 0.68
    llen = math.sqrt(lx * lx + ly * ly + lz * lz)
    lx, ly, lz = lx / llen, ly / llen, lz / llen

    ndotl = np.clip(nx * lx + ny * ly + nz * lz, 0.0, 1.0)
    # Blinn-Phong specular ridge along bevel edges!
    hx, hy, hz = lx, ly, lz + 1.0
    hlen = math.sqrt(hx * hx + hy * hy + hz * hz)
    spec = np.power(np.clip(nx * (hx / hlen) + ny * (hy / hlen) + nz * (hz / hlen), 0.0, 1.0), 14.0)

    yy = np.linspace(0.0, 1.0, S, dtype=np.float32)[:, None]
    c0 = np.array(col_top, dtype=np.float32)
    c1 = np.array(col_bot, dtype=np.float32)
    cs = np.array(col_spec, dtype=np.float32)

    base = c0 * (1.0 - yy) + c1 * yy
    lit = base * (0.48 + 0.72 * ndotl[..., None])
    # Center ridge sheen
    ridge = np.clip(height * 0.30, 0.0, 0.30)[..., None]
    rgb = np.clip(lit + cs * (spec[..., None] * 0.62 + ridge * 0.35), 0.0, 1.0)

    out = np.zeros((S, S, 4), dtype=np.float32)
    out[..., :3] = rgb
    out[..., 3] = m

    if outline_col is not None and outline_px > 0:
        out_dist = distance_transform_edt(~binary).astype(np.float32)
        rim = np.clip(1.0 - np.maximum(0.0, out_dist - 0.5) / outline_px, 0.0, 1.0)
        rim_layer = np.zeros((S, S, 4), dtype=np.float32)
        rim_layer[..., :3] = np.array(outline_col[:3], dtype=np.float32)
        rim_layer[..., 3] = rim * (outline_col[3] if len(outline_col) > 3 else 0.85)
        out = alpha_over(rim_layer, out)
    return out


def pil_mask_canvas():
    img = Image.new("L", (S, S), 0)
    return img, ImageDraw.Draw(img)


def to_mask(img: Image.Image) -> np.ndarray:
    return np.asarray(img, dtype=np.float32) / 255.0


def draw_tapered_curve(draw: ImageDraw.ImageDraw, pts, w_start, w_mid, w_end, steps=120):
    """Draws a smooth quadratic/poly tapered calligraphic ribbon into an L-mode PIL mask."""
    if len(pts) < 2:
        return
    # Resample polyline smoothly using Catmull-Rom or piecewise linear subdivisions
    dense = []
    n = len(pts)
    for i in range(steps + 1):
        u = i / steps
        if n == 2:
            x = pts[0][0] * (1 - u) + pts[1][0] * u
            y = pts[0][1] * (1 - u) + pts[1][1] * u
        elif n == 3:
            # Quadratic Bezier
            x = (1 - u) ** 2 * pts[0][0] + 2 * (1 - u) * u * pts[1][0] + u ** 2 * pts[2][0]
            y = (1 - u) ** 2 * pts[0][1] + 2 * (1 - u) * u * pts[1][1] + u ** 2 * pts[2][1]
        else:
            # Cubic Bezier if 4 points, else polyline
            if n == 4:
                x = ((1 - u) ** 3 * pts[0][0] + 3 * (1 - u) ** 2 * u * pts[1][0] +
                     3 * (1 - u) * u ** 2 * pts[2][0] + u ** 3 * pts[3][0])
                y = ((1 - u) ** 3 * pts[0][1] + 3 * (1 - u) ** 2 * u * pts[1][1] +
                     3 * (1 - u) * u ** 2 * pts[2][1] + u ** 3 * pts[3][1])
            else:
                seg = min(n - 2, int(u * (n - 1)))
                lu = u * (n - 1) - seg
                x = pts[seg][0] * (1 - lu) + pts[seg + 1][0] * lu
                y = pts[seg][1] * (1 - lu) + pts[seg + 1][1] * lu
        dense.append((x, y))

    for i in range(len(dense)):
        u = i / max(1, len(dense) - 1)
        if u < 0.5:
            w = w_start + (w_mid - w_start) * (u * 2.0)
        else:
            w = w_mid + (w_end - w_mid) * ((u - 0.5) * 2.0)
        r = max(1.0, w * 0.5)
        x, y = dense[i]
        draw.ellipse((x - r, y - r, x + r, y + r), fill=255)


def draw_tapered_arc(draw: ImageDraw.ImageDraw, cx, cy, rad, a0, a1, w0, wmid, w1, steps=120):
    for i in range(steps + 1):
        u = i / steps
        ang = a0 + (a1 - a0) * u
        w = (w0 + (wmid - w0) * (u * 2.0)) if u < 0.5 else (wmid + (w1 - wmid) * ((u - 0.5) * 2.0))
        r = max(1.0, w * 0.5)
        x = cx + math.cos(ang) * rad
        y = cy + math.sin(ang) * rad
        draw.ellipse((x - r, y - r, x + r, y + r), fill=255)


def draw_star_flare(canvas: np.ndarray, x, y, rad, color, alpha=0.95) -> np.ndarray:
    img, d = pil_mask_canvas()
    # 4-point crisp diamond star flare
    for ang_deg, scale in [(0, 1.0), (90, 1.0), (45, 0.42), (135, 0.42)]:
        a = math.radians(ang_deg)
        ca, sa = math.cos(a), math.sin(a)
        l = rad * scale
        w = rad * 0.14 * scale
        pts = [
            (x + ca * l, y + sa * l),
            (x - sa * w, y + ca * w),
            (x - ca * l, y - sa * l),
            (x + sa * w, y - ca * w),
        ]
        d.polygon(pts, fill=255)
    m = to_mask(img)
    canvas = add_glow(canvas, m, color, sigma=rad * 0.35, strength=0.75 * alpha)
    layer = np.zeros((S, S, 4), dtype=np.float32)
    layer[..., :3] = np.array([1.0, 1.0, 1.0], dtype=np.float32)
    layer[..., 3] = m * alpha
    return alpha_over(canvas, layer)


def reg_poly(cx, cy, rx, ry, sides, rot_rad=0.0):
    return [(cx + math.cos(rot_rad + 2 * math.pi * i / sides) * rx,
             cy + math.sin(rot_rad + 2 * math.pi * i / sides) * ry) for i in range(sides)]


def compose_skill_icon(primary_mask, secondary_mask, pal_primary, pal_secondary, glow_col, sparkles=()):
    """Unified multi-pass Ori/Silksong luminous skill artwork pipeline."""
    c = new_canvas()
    union = np.clip(primary_mask + secondary_mask * 0.8, 0.0, 1.0)
    # 1. Atmospheric colored aura
    c = add_glow(c, union, glow_col, sigma=30.0, strength=0.72)
    # 2. Secondary ornate layer (slightly darker metallic/energy tint)
    if np.any(secondary_mask > 0.05):
        sec_layer = shade_metallic_mask(
            secondary_mask, pal_secondary[0], pal_secondary[1],
            bevel_px=12.0, outline_col=(0.02, 0.06, 0.12, 0.78), outline_px=4.0
        )
        c = alpha_over(c, sec_layer)
    # 3. Primary hero silhouette (bright ivory-to-accent metallic bevel!)
    if np.any(primary_mask > 0.05):
        pri_layer = shade_metallic_mask(
            primary_mask, pal_primary[0], pal_primary[1],
            bevel_px=18.0, outline_col=(0.02, 0.06, 0.14, 0.90), outline_px=5.0
        )
        c = alpha_over(c, pri_layer)
    # 4. Crisp specular star glints
    for sx, sy, sr in sparkles:
        c = draw_star_flare(c, sx, sy, sr, glow_col, alpha=0.92)
    return c


# =========================================================================
# 18 ACTIVE SKILL ICONS (CELLS 0..17)
# =========================================================================

PAL_SILK_PRI = ((0.96, 1.00, 1.00), (0.56, 0.95, 0.94))
PAL_SILK_SEC = ((0.44, 0.92, 0.95), (0.14, 0.56, 0.72))
GLOW_SILK    = (0.36, 0.96, 0.94)

PAL_AEGIS_PRI = ((1.00, 0.97, 0.84), (0.96, 0.72, 0.24))
PAL_AEGIS_SEC = ((0.95, 0.58, 0.22), (0.62, 0.24, 0.14))
GLOW_AEGIS    = (1.00, 0.78, 0.28)

PAL_ASTRAL_PRI = ((0.94, 0.99, 1.00), (0.48, 0.84, 1.00))
PAL_ASTRAL_SEC = ((0.70, 0.82, 1.00), (0.28, 0.44, 0.88))
GLOW_ASTRAL    = (0.46, 0.84, 1.00)


def optical_shift(arr: np.ndarray, dx: float, dy: float) -> np.ndarray:
    """Subpixel shift in 512x512 supersampled space for optical centering inside circular sockets."""
    if dx == 0.0 and dy == 0.0:
        return arr
    out = np.zeros_like(arr)
    for ch in range(4):
        out[..., ch] = np.clip(ndi_shift(arr[..., ch], (dy, dx), order=3, mode="constant", cval=0.0), 0.0, 1.0)
    return out


# Hand-tuned optical centering shifts (dx, dy) in 512x512 supersampled pixels
# (divide by 2 for 256x256 output atlas cell coordinates).
SKILL_OPTICAL_OFFSETS = {
    0:  (-14.0,   0.0),  # SilkHarpoon: balance tip flare vs hilt ring inside circular orb
    3:  ( -4.0, -20.0),  # SilkStep: lift arc+needles vertically & balance heavy curve head
    5:  (-22.0,  -6.0),  # PhantomFlurry: pull right-weighted crescents into center
    8:  (  0.0,  -6.0),  # LumenSlam: slight lift to counter heavy bottom shockwaves
    11: (  0.0,  10.0),  # MountainBreaker: give top apex star equal rim clearance
    12: (-22.0,  22.0),  # OriBash: equalize cyan launch & amber recoil tips diagonally
    13: (-14.0,   0.0),  # VengefulSpirit: pull heavy right crescent toward center
    14: (  0.0,  30.0),  # AbyssShriek: bring high spire tip away from upper rim
    16: (-21.0,   0.0),  # BlinkArrow: center arrow shaft tip-to-tail horizontally
}
LOCK_OPTICAL_OFFSET = (0.0, -4.0)  # LockSeal (cell 37): balance shackle vs octagonal body


def make_skill_icon(idx: int) -> np.ndarray:
    p_img, pd = pil_mask_canvas()
    s_img, sd = pil_mask_canvas()
    sparkles = []

    if idx == 0:  # SilkHarpoon (丝线飞针 — sleek Silksong long needle + ring eye + aerodynamic wind ribbons)
        ang = -0.58
        ca, sa = math.cos(ang), math.sin(ang)
        px, py = -sa, ca
        tip = (CX + ca * 188, CY + sa * 188)
        mid = (CX - ca * 55, CY - sa * 55)
        butt = (CX - ca * 112, CY - sa * 112)
        # Sleek tapered needle blade
        blade = [
            tip,
            (mid[0] + px * 26, mid[1] + py * 26),
            (butt[0] + px * 15, butt[1] + py * 15),
            (butt[0] - px * 15, butt[1] - py * 15),
            (mid[0] - px * 26, mid[1] - py * 26),
        ]
        pd.polygon(blade, fill=255)
        # Hollow needle ring eye at hilt
        ring_c = (butt[0] - ca * 34, butt[1] - sa * 34)
        pd.ellipse((ring_c[0] - 42, ring_c[1] - 42, ring_c[0] + 42, ring_c[1] + 42), fill=255)
        pd.ellipse((ring_c[0] - 20, ring_c[1] - 20, ring_c[0] + 20, ring_c[1] + 20), fill=0)
        # Fluted fuller groove down center
        pd.line([(CX + ca * 110, CY + sa * 110), (mid[0], mid[1])], fill=0, width=7)
        # Sweeping aerodynamic wind ribbons (NO rope!)
        draw_tapered_curve(sd, [(CX - ca * 165 + px * 58, CY - sa * 165 + py * 58),
                                (CX + px * 78, CY + py * 78),
                                (CX + ca * 125 + px * 32, CY + sa * 125 + py * 32)], 3, 18, 2)
        draw_tapered_curve(sd, [(CX - ca * 155 - px * 62, CY - sa * 155 - py * 62),
                                (CX - px * 72, CY - py * 72),
                                (CX + ca * 115 - px * 34, CY + sa * 115 - py * 34)], 3, 16, 2)
        sparkles = [(tip[0], tip[1], 44), (CX + px * 55, CY + py * 55, 22)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 1:  # ThreadStorm (丝刃风暴 — swirling layered 6-whirl silken tempest!)
        for k in range(3):
            base = k * (2 * math.pi / 3.0)
            draw_tapered_arc(pd, CX, CY, 152, base, base + 1.65, 4, 24, 3)
            draw_tapered_arc(sd, CX, CY, 108, base + 0.65, base + 2.25, 3, 20, 2)
            draw_tapered_arc(pd, CX, CY, 64, base + 1.35, base + 2.75, 3, 16, 2)
        # Radiant whirlwind core star
        pd.polygon(reg_poly(CX, CY, 34, 34, 4, 0.0), fill=255)
        sparkles = [(CX, CY, 38), (CX + 135, CY - 75, 24), (CX - 130, CY + 85, 24)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 2:  # CrossStitch (千丝穿刺 — dramatic triple intersecting silver blade slashes + faceted flash!)
        for ang, length, w in [(-0.62, 185, 26), (0.62, 185, 26), (0.0, 200, 18)]:
            ca, sa = math.cos(ang), math.sin(ang)
            px, py = -sa, ca
            pts = [
                (CX + ca * length, CY + sa * length),
                (CX + px * w, CY + py * w),
                (CX - ca * length, CY - sa * length),
                (CX - px * w, CY - py * w),
            ]
            (pd if abs(ang) > 0.1 else sd).polygon(pts, fill=255)
        # Layered outer diamond shock ring
        sd.polygon(reg_poly(CX, CY, 96, 96, 4, 0.0), outline=255, width=10)
        pd.polygon(reg_poly(CX, CY, 44, 44, 4, 0.0), fill=255)
        sparkles = [(CX, CY, 54), (CX + 150, CY - 95, 26), (CX - 150, CY + 95, 26)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 3:  # SilkStep (迅影连步 — sweeping acrobatic backflip silk arc + 3 darting needles)
        draw_tapered_curve(sd, [(CX + 145, CY + 125), (CX + 95, CY - 155), (CX - 155, CY - 45)], 6, 36, 4)
        draw_tapered_curve(pd, [(CX + 135, CY + 85), (CX + 65, CY - 115), (CX - 125, CY - 35)], 4, 22, 3)
        for ang, dist in [(-0.22, 165), (0.20, 178), (0.62, 160)]:
            ca, sa = math.cos(ang), math.sin(ang)
            px, py = -sa, ca
            ox, oy = CX - 52, CY + 36
            tip = (ox + ca * dist, oy + sa * dist)
            tail = (ox + ca * 22, oy + sa * 22)
            pd.polygon([tip, (tail[0] + px * 14, tail[1] + py * 14),
                        (tail[0] - ca * 22, tail[1] - sa * 22),
                        (tail[0] - px * 14, tail[1] - py * 14)], fill=255)
        sparkles = [(CX - 135, CY - 40, 32), (CX + 118, CY + 70, 26)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 4:  # SilkSnare (缚丝灵阱 — intricate woven spiderweb mandala + crystalline dew nodes)
        for rad, width, target in [(166, 12, sd), (118, 10, pd), (70, 8, sd)]:
            pts = reg_poly(CX, CY, rad, rad, 8, math.pi / 8)
            for i in range(8):
                a, b = pts[i], pts[(i + 1) % 8]
                mid = ((a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5)
                # Slight inward web sag
                sag = (CX + (mid[0] - CX) * 0.86, CY + (mid[1] - CY) * 0.86)
                draw_tapered_curve(target, [a, sag, b], width, width * 0.75, width, steps=22)
        for i in range(8):
            a = math.pi / 8 + i * (math.pi / 4)
            pd.line([(CX, CY), (CX + math.cos(a) * 186, CY + math.sin(a) * 186)], fill=255, width=10)
            nx, ny = CX + math.cos(a) * 166, CY + math.sin(a) * 166
            pd.ellipse((nx - 12, ny - 12, nx + 12, ny + 12), fill=255)
        pd.polygon(reg_poly(CX, CY, 38, 38, 8, math.pi / 8), fill=255)
        sparkles = [(CX, CY, 44)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 5:  # PhantomFlurry (织影瞬华 — 5 flickering zig-zag phantom slashes + crescent speed trails)
        zig = [(CX - 150, CY - 115), (CX + 135, CY - 62), (CX - 130, CY + 4), (CX + 148, CY + 62), (CX - 110, CY + 130)]
        for i in range(len(zig) - 1):
            draw_tapered_curve(pd, [zig[i], zig[i + 1]], 10, 26, 8, steps=36)
        for k in [-1, 0, 1]:
            draw_tapered_arc(sd, CX - 40 + k * 55, CY, 138, -0.95, 0.95, 4, 24, 4)
        sparkles = [(CX + 135, CY - 62, 34), (CX + 148, CY + 62, 36), (CX - 130, CY + 4, 28)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_SILK_PRI, PAL_SILK_SEC, GLOW_SILK, sparkles)

    if idx == 6:  # TaiChiParry (玄罡弹反 — Nine-Sols sacred golden Bagua octagon + glossy Yin-Yang!)
        # Outer Bagua octagon ring + 8 trigram dashes
        sd.polygon(reg_poly(CX, CY, 182, 182, 8, math.pi / 8), fill=255)
        sd.polygon(reg_poly(CX, CY, 152, 152, 8, math.pi / 8), fill=0)
        # Yin-Yang crisp S-halves
        r = 114
        yy_grid, xx_grid = np.mgrid[0:S, 0:S]
        dx = xx_grid - CX
        dy = yy_grid - CY
        dist_c = np.sqrt(dx * dx + dy * dy)
        dist_top = np.sqrt(dx * dx + (dy + r * 0.5) ** 2)
        dist_bot = np.sqrt(dx * dx + (dy - r * 0.5) ** 2)
        yang = (dist_c <= r) & (((dx >= 0) & (dist_bot > r * 0.5)) | (dist_top <= r * 0.5))
        yang = yang & (dist_top > r * 0.17)
        yang = yang | (dist_bot <= r * 0.17)
        yin = (dist_c <= r) & (~yang)
        # Outer crisp ring around Yin-Yang
        ring = (dist_c <= r + 14) & (dist_c >= r - 2)
        p_mask = np.clip(yang.astype(np.float32) + ring.astype(np.float32), 0.0, 1.0)
        s_mask = np.clip(to_mask(s_img) + yin.astype(np.float32) * 0.65, 0.0, 1.0)
        sparkles = [(CX, CY - r * 0.5, 22), (CX + 150, CY - 95, 28)]
        return compose_skill_icon(p_mask, s_mask, PAL_AEGIS_PRI, PAL_AEGIS_SEC, GLOW_AEGIS, sparkles)

    if idx == 7:  # TalismanBlast (萤火贴符 — authentic Nine Sols glowing Taoist Fu paper talisman + vivid vermilion calligraphy ON TOP!)
        # Notched Taoist golden paper slip on secondary base layer
        slip = [
            (CX - 82, CY - 156), (CX + 82, CY - 156),
            (CX + 96, CY - 140), (CX + 96, CY + 140),
            (CX + 82, CY + 156), (CX - 82, CY + 156),
            (CX - 96, CY + 140), (CX - 96, CY - 140),
        ]
        sd.polygon(slip, fill=255)
        sd.rectangle((CX - 68, CY - 130, CX + 68, CY + 130), outline=0, width=9)
        # Sacred calligraphic zigzag Fu script + bursting sparks on PRIMARY layer so it renders vividly ON TOP of the golden slip!
        pd.ellipse((CX - 20, CY - 120, CX + 20, CY - 88), fill=255)
        pd.line([(CX - 48, CY - 92), (CX + 48, CY - 92)], fill=255, width=15)
        pd.line([(CX - 36, CY - 62), (CX + 36, CY - 62)], fill=255, width=13)
        draw_tapered_curve(pd, [(CX, CY - 102), (CX - 42, CY - 18), (CX + 44, CY + 24), (CX - 12, CY + 114)], 16, 22, 10)
        pd.line([(CX - 36, CY + 62), (CX + 36, CY + 62)], fill=255, width=13)
        for sx, sy, ex, ey in [(-112, -66, -170, -104), (112, -66, 170, -104),
                               (-112, 66, -170, 104), (112, 66, 170, 104)]:
            draw_tapered_curve(pd, [(CX + sx, CY + sy), (CX + ex, CY + ey)], 16, 12, 3)
        sparkles = [(CX, CY, 38)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), ((1.0, 0.44, 0.16), (0.82, 0.12, 0.08)), PAL_AEGIS_PRI, GLOW_AEGIS, sparkles)

    if idx == 8:  # LumenSlam (裂辉重击 — descending golden meteoric halberd + twin silky shockwave ripples!)
        pd.polygon([(CX, CY + 125), (CX - 86, CY - 28), (CX - 34, CY - 46), (CX - 28, CY - 178),
                    (CX + 28, CY - 178), (CX + 34, CY - 46), (CX + 86, CY - 28)], fill=255)
        pd.polygon([(CX, CY + 54), (CX - 14, CY - 34), (CX, CY - 130), (CX + 14, CY - 34)], fill=0)
        for rx, ry, w in [(178, 52, 18), (122, 34, 14)]:
            for i in range(160):
                u = i / 159.0
                a = -0.15 + (math.pi + 0.30) * u
                r = w * (0.35 + 0.65 * math.sin(u * math.pi)) * 0.5
                x = CX + math.cos(a) * rx
                y = CY + 116 + math.sin(a) * ry
                sd.ellipse((x - r, y - r, x + r, y + r), fill=255)
        sparkles = [(CX, CY + 125, 48)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_AEGIS_PRI, PAL_AEGIS_SEC, GLOW_AEGIS, sparkles)

    if idx == 9:  # UnboundedCounter (无量破煞 — explosive 8-ray golden Daoist sunburst + counter ring!)
        for i in range(8):
            a = i * (math.pi / 4)
            ca, sa = math.cos(a), math.sin(a)
            px, py = -sa, ca
            outer = 186 if i % 2 == 0 else 144
            w = 24 if i % 2 == 0 else 16
            target = pd if i % 2 == 0 else sd
            target.polygon([
                (CX + ca * outer, CY + sa * outer),
                (CX + ca * 76 + px * w, CY + sa * 76 + py * w),
                (CX + ca * 56, CY + sa * 56),
                (CX + ca * 76 - px * w, CY + sa * 76 - py * w),
            ], fill=255)
        pd.ellipse((CX - 94, CY - 94, CX + 94, CY + 94), fill=255)
        pd.ellipse((CX - 64, CY - 64, CX + 64, CY + 64), fill=0)
        sd.ellipse((CX - 42, CY - 42, CX + 42, CY + 42), fill=255)
        sparkles = [(CX, CY, 52)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_AEGIS_PRI, PAL_AEGIS_SEC, GLOW_AEGIS, sparkles)

    if idx == 10:  # VajraAegis (金刚罡盾 — fortress hexagonal sacred shield + embossed Vajra cross!)
        # Outer shield plate
        sd.polygon(reg_poly(CX, CY, 174, 184, 8, math.pi / 8), fill=255)
        sd.polygon(reg_poly(CX, CY, 134, 144, 8, math.pi / 8), fill=0)
        # Inner solid diamond-shield crest
        pd.polygon([(CX, CY - 156), (CX + 116, CY - 82), (CX + 96, CY + 68), (CX, CY + 162),
                    (CX - 96, CY + 68), (CX - 116, CY - 82)], fill=255)
        pd.polygon([(CX, CY - 112), (CX + 78, CY - 58), (CX + 62, CY + 48), (CX, CY + 114),
                    (CX - 62, CY + 48), (CX - 78, CY - 58)], fill=0)
        # Central Vajra thunderbolt diamond
        pd.polygon([(CX, CY - 86), (CX + 34, CY), (CX, CY + 86), (CX - 34, CY)], fill=255)
        pd.polygon([(CX - 66, CY), (CX, CY - 24), (CX + 66, CY), (CX, CY + 24)], fill=255)
        sparkles = [(CX, CY, 40), (CX, CY - 156, 26)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_AEGIS_PRI, PAL_AEGIS_SEC, GLOW_AEGIS, sparkles)

    if idx == 11:  # MountainBreaker (太乙镇岳 — monumental golden Daoist Mountain-Seal monolith + quake cracks!)
        # Stepped sacred peak monolith
        pd.polygon([(CX, CY - 170), (CX + 154, CY + 92), (CX - 154, CY + 92)], fill=255)
        # Carved Daoist Mountain Seal inner cutouts (山 character stylized into architecture!)
        pd.polygon([(CX, CY - 92), (CX + 94, CY + 62), (CX - 94, CY + 62)], fill=0)
        pd.rectangle((CX - 18, CY - 102, CX + 18, CY + 68), fill=255)
        pd.rectangle((CX - 66, CY - 18, CX + 66, CY + 14), fill=255)
        # Base ground shock plates & shattering fissures
        sd.rectangle((CX - 178, CY + 112, CX + 178, CY + 142), fill=255)
        draw_tapered_curve(sd, [(CX - 146, CY + 166), (CX - 68, CY + 180), (CX, CY + 160)], 10, 16, 14)
        draw_tapered_curve(sd, [(CX + 146, CY + 166), (CX + 68, CY + 180), (CX, CY + 160)], 10, 16, 14)
        sparkles = [(CX, CY - 170, 44), (CX, CY, 30)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_AEGIS_PRI, PAL_AEGIS_SEC, GLOW_AEGIS, sparkles)

    if idx == 12:  # OriBash (溯光猛击 — Ori luminous anchor ring + bold cyan launch arrow & opposing golden recoil!)
        # Central luminous anchor ring
        pd.ellipse((CX - 64, CY - 64, CX + 64, CY + 64), fill=255)
        pd.ellipse((CX - 34, CY - 34, CX + 34, CY + 34), fill=0)
        # Forward upward launch arrow (primary bright sapphire-white)
        ang = -math.pi * 0.25
        ca, sa = math.cos(ang), math.sin(ang)
        px, py = -sa, ca
        tip = (CX + ca * 194, CY + sa * 194)
        neck = (CX + ca * 110, CY + sa * 110)
        base = (CX + ca * 58, CY + sa * 58)
        pd.polygon([
            tip,
            (neck[0] + px * 58, neck[1] + py * 58),
            (neck[0] + px * 22, neck[1] + py * 22),
            (base[0] + px * 18, base[1] + py * 18),
            (base[0] - px * 18, base[1] - py * 18),
            (neck[0] - px * 22, neck[1] - py * 22),
            (neck[0] - px * 58, neck[1] - py * 58),
        ], fill=255)
        # Opposing amber-gold recoil arrow (secondary)
        tip2 = (CX - ca * 176, CY - sa * 176)
        neck2 = (CX - ca * 110, CY - sa * 110)
        base2 = (CX - ca * 58, CY - sa * 58)
        sd.polygon([
            tip2,
            (neck2[0] + px * 42, neck2[1] + py * 42),
            (neck2[0] + px * 15, neck2[1] + py * 15),
            (base2[0] + px * 13, base2[1] + py * 13),
            (base2[0] - px * 13, base2[1] - py * 13),
            (neck2[0] - px * 15, neck2[1] - py * 15),
            (neck2[0] - px * 42, neck2[1] - py * 42),
        ], fill=255)
        sparkles = [(tip[0], tip[1], 36), (CX, CY, 34)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, ((1.0, 0.88, 0.44), (0.88, 0.50, 0.16)), GLOW_ASTRAL, sparkles)

    if idx == 13:  # VengefulSpirit (灵光冲击波 — blazing forward comet crescent wave + trailing astral ribbons!)
        draw_tapered_arc(pd, CX - 10, CY, 148, -1.28, 1.28, 8, 46, 8)
        draw_tapered_arc(sd, CX - 42, CY, 122, -1.08, 1.08, 6, 30, 6)
        # Sweeping comet core streams
        draw_tapered_curve(pd, [(CX - 182, CY), (CX + 115, CY)], 10, 38, 16)
        draw_tapered_curve(sd, [(CX - 168, CY - 62), (CX + 46, CY - 46)], 6, 20, 4)
        draw_tapered_curve(sd, [(CX - 168, CY + 62), (CX + 46, CY + 46)], 6, 20, 4)
        sparkles = [(CX + 135, CY, 48), (CX + 62, CY - 102, 24), (CX + 62, CY + 102, 24)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, PAL_ASTRAL_SEC, GLOW_ASTRAL, sparkles)

    if idx == 14:  # AbyssShriek (星穹光柱 — three soaring celestial spire beams rising from crescent crown!)
        # Center cathedral beam
        pd.polygon([(CX, CY - 196), (CX + 48, CY + 128), (CX - 48, CY + 128)], fill=255)
        # Side flanking spire beams
        sd.polygon([(CX - 106, CY - 134), (CX - 54, CY + 124), (CX - 142, CY + 124)], fill=255)
        sd.polygon([(CX + 106, CY - 134), (CX + 142, CY + 124), (CX + 54, CY + 124)], fill=255)
        # Luminous crescent base crown
        draw_tapered_arc(pd, CX, CY + 150, 154, -math.pi * 0.88, -math.pi * 0.12, 6, 26, 6)
        sparkles = [(CX, CY - 182, 44), (CX - 106, CY - 122, 28), (CX + 106, CY - 122, 28)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, PAL_ASTRAL_SEC, GLOW_ASTRAL, sparkles)

    if idx == 15:  # SpiritSentry (星尘哨卫 — radiant 8-point celestial star + twin tilted astrolabe rings!)
        # Twin tilted elliptical orbital rings
        for rot in [0.50, -0.50]:
            ca, sa = math.cos(rot), math.sin(rot)
            pts = []
            for i in range(60):
                u = 2 * math.pi * i / 60
                lx, ly = math.cos(u) * 172, math.sin(u) * 72
                pts.append((CX + lx * ca - ly * sa, CY + lx * sa + ly * ca))
            for i in range(len(pts)):
                a, b = pts[i], pts[(i + 1) % len(pts)]
                sd.line([a, b], fill=255, width=12)
        # Sharp 4-point primary star + 4 diagonal crystal rays
        for ang, l, w, tgt in [(0, 124, 30, pd), (math.pi / 2, 124, 30, pd),
                               (math.pi / 4, 78, 16, sd), (3 * math.pi / 4, 78, 16, sd)]:
            ca, sa = math.cos(ang), math.sin(ang)
            px, py = -sa, ca
            tgt.polygon([(CX + ca * l, CY + sa * l), (CX + px * w, CY + py * w),
                         (CX - ca * l, CY - sa * l), (CX - px * w, CY - py * w)], fill=255)
        # Orbiting sentinel pearl
        pd.ellipse((CX + 108, CY - 108, CX + 152, CY - 64), fill=255)
        sparkles = [(CX, CY, 44), (CX + 130, CY - 86, 30)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, PAL_ASTRAL_SEC, GLOW_ASTRAL, sparkles)

    if idx == 16:  # BlinkArrow (折光瞬箭 — faceted crystal arrow piercing through a smooth glowing warp portal!)
        for i in range(180):
            u = 2 * math.pi * i / 180
            x = CX - 32 + math.cos(u) * 66
            y = CY + math.sin(u) * 144
            r = 10.0 + 4.0 * abs(math.sin(u))
            sd.ellipse((x - r, y - r, x + r, y + r), fill=255)
        # Sleek faceted crystal arrow
        pd.polygon([
            (CX + 190, CY), (CX + 78, CY - 62), (CX + 98, CY - 18), (CX - 154, CY - 14),
            (CX - 184, CY - 46), (CX - 134, CY), (CX - 184, CY + 46),
            (CX - 154, CY + 14), (CX + 98, CY + 18), (CX + 78, CY + 62),
        ], fill=255)
        sparkles = [(CX + 186, CY, 42), (CX - 32, CY - 140, 26), (CX - 32, CY + 140, 26)]
        return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, PAL_ASTRAL_SEC, GLOW_ASTRAL, sparkles)

    # idx == 17: StarfallNova (星落天穹 — symmetric celestial crown fanning 3 golden-sapphire meteors!)
    pd.polygon(reg_poly(CX, CY - 126, 46, 46, 4, 0.0), fill=255)
    sd.ellipse((CX - 66, CY - 192, CX + 66, CY - 60), outline=255, width=10)
    for sx, sy, ex, ey, w, tgt in [
        (-84, -40, -132, 128, 24, sd),
        (0, -58, 0, 162, 34, pd),
        (84, -40, 132, 128, 24, sd),
    ]:
        draw_tapered_curve(tgt, [(CX + sx, CY + sy), (CX + ex, CY + ey)], 6, w * 0.7, w)
        tgt.ellipse((CX + ex - w * 0.7, CY + ey - w * 0.7, CX + ex + w * 0.7, CY + ey + w * 0.7), fill=255)
    sparkles = [(CX, CY - 126, 42), (CX, CY + 160, 38), (CX - 132, CY + 126, 24), (CX + 132, CY + 126, 24)]
    return compose_skill_icon(to_mask(p_img), to_mask(s_img), PAL_ASTRAL_PRI, ((1.0, 0.90, 0.48), (0.86, 0.56, 0.22)), GLOW_ASTRAL, sparkles)


# =========================================================================
# 16 CARVED NINE-SOLS OCTAGONAL JADE MEDALLIONS (CELLS 18..33)
# =========================================================================

JADE_PALETTES = [
    # (dark_rim, bright_body, glow_core, seal_highlight)
    ((0.08, 0.34, 0.26), (0.34, 0.90, 0.68), (0.72, 1.00, 0.88)),  # 0 QuickSlash (Emerald)
    ((0.08, 0.32, 0.38), (0.28, 0.88, 0.90), (0.72, 1.00, 0.98)),  # 1 MarkOfPride (Cyan Jade)
    ((0.22, 0.12, 0.38), (0.62, 0.42, 0.96), (0.88, 0.76, 1.00)),  # 2 SharpShadow (Amethyst)
    ((0.10, 0.30, 0.44), (0.42, 0.86, 1.00), (0.82, 0.97, 1.00)),  # 3 FlowingSilk (Ice Azure)
    ((0.12, 0.26, 0.48), (0.44, 0.74, 1.00), (0.80, 0.92, 1.00)),  # 4 HedgehogJade (Nine Sols Cobalt)
    ((0.40, 0.10, 0.16), (0.94, 0.36, 0.46), (1.00, 0.78, 0.82)),  # 5 ThornsOfAgony (Crimson)
    ((0.08, 0.38, 0.32), (0.40, 0.96, 0.80), (0.80, 1.00, 0.94)),  # 6 QuickBind (Spring Mint)
    ((0.26, 0.32, 0.42), (0.78, 0.90, 1.00), (0.98, 1.00, 1.00)),  # 7 ShamanStone (Pale Astral)
    ((0.14, 0.20, 0.46), (0.46, 0.68, 1.00), (0.82, 0.92, 1.00)),  # 8 SoulCatcher (Deep Sapphire)
    ((0.42, 0.28, 0.08), (0.96, 0.78, 0.32), (1.00, 0.95, 0.72)),  # 9 UnbreakableHeart (Imperial Gold)
    ((0.44, 0.16, 0.08), (0.98, 0.56, 0.24), (1.00, 0.86, 0.64)),  # 10 ReviveBead (Amber Vermilion)
    ((0.46, 0.08, 0.08), (0.98, 0.30, 0.24), (1.00, 0.74, 0.64)),  # 11 LastStand (Blood Flame)
    ((0.08, 0.30, 0.42), (0.46, 0.90, 0.98), (0.84, 1.00, 1.00)),  # 12 StasisJade (Glacier Jade)
    ((0.10, 0.26, 0.44), (0.38, 0.80, 1.00), (0.82, 0.96, 1.00)),  # 13 SkyDancer (Sky Cerulean)
    ((0.08, 0.36, 0.22), (0.36, 0.92, 0.60), (0.78, 1.00, 0.86)),  # 14 BreatherJade (Vitality Nephrite)
    ((0.32, 0.32, 0.10), (0.90, 0.88, 0.38), (1.00, 0.98, 0.76)),  # 15 Windstrider (Chartreuse Gold)
]


def draw_jade_seal_mask(jid: int) -> np.ndarray:
    """Draws an intricate, unmistakable carved ancient-seal relief mask for Jade 0..15."""
    img, d = pil_mask_canvas()
    cx, cy = CX, CY - 8
    r = 104.0

    if jid == 0:  # QuickSlash: Twin sweeping twin-edge crescent saber slashes + sparks
        draw_tapered_curve(d, [(cx - 78, cy + 56), (cx - 12, cy - 18), (cx + 76, cy - 72)], 6, 22, 4)
        draw_tapered_curve(d, [(cx - 48, cy + 82), (cx + 22, cy + 16), (cx + 88, cy - 34)], 5, 20, 4)
        draw_tapered_curve(d, [(cx - 72, cy - 34), (cx + 8, cy - 48)], 5, 12, 3)
        d.polygon(reg_poly(cx + 50, cy + 54, 16, 16, 4, 0.0), fill=255)
    elif jid == 1:  # MarkOfPride: Sweeping crescent moon glaive blade + radiating notch
        draw_tapered_arc(d, cx - 22, cy, 88, -1.35, 1.35, 6, 28, 6)
        draw_tapered_arc(d, cx - 44, cy, 56, -1.10, 1.10, 4, 14, 4)
        draw_tapered_curve(d, [(cx - 88, cy), (cx + 58, cy)], 8, 16, 6)
        d.polygon([(cx + 76, cy), (cx + 42, cy - 18), (cx + 42, cy + 18)], fill=255)
    elif jid == 2:  # SharpShadow: Twin layered phantom void-chevrons piercing an eclipse crescent
        for off, w in [(-24, 16), (26, 20)]:
            draw_tapered_curve(d, [(cx + off - 44, cy - 64), (cx + off + 36, cy)], 8, w, 12)
            draw_tapered_curve(d, [(cx + off + 36, cy), (cx + off - 44, cy + 64)], 12, w, 8)
        d.ellipse((cx - 84, cy - 18, cx - 48, cy + 18), fill=255)
    elif jid == 3:  # FlowingSilk: Endless intertwined Daoist infinity ribbon + twin pearls
        pts1, pts2 = [], []
        for i in range(65):
            t = 2 * math.pi * i / 64
            denom = 1.0 + math.sin(t) ** 2
            x = cx + (88.0 * math.cos(t)) / denom
            y = cy + (96.0 * math.sin(t) * math.cos(t)) / denom
            d.ellipse((x - 9, y - 9, x + 9, y + 9), fill=255)
        d.ellipse((cx - 50, cy - 12, cx - 26, cy + 12), fill=255)
        d.ellipse((cx + 26, cy - 12, cx + 50, cy + 12), fill=255)
    elif jid == 4:  # HedgehogJade: Iconic Nine Sols coiled counter-spiral + spiked cardinal prongs!
        draw_tapered_arc(d, cx - 32, cy - 10, 38, -0.2, math.pi * 1.48, 8, 18, 6)
        draw_tapered_arc(d, cx + 32, cy + 10, 38, math.pi - 0.2, math.pi * 2.48, 8, 18, 6)
        for ang in [0, math.pi / 2, math.pi, 3 * math.pi / 2]:
            ca, sa = math.cos(ang), math.sin(ang)
            px, py = -sa, ca
            d.polygon([(cx + ca * 94, cy + sa * 94),
                       (cx + ca * 56 + px * 11, cy + sa * 56 + py * 11),
                       (cx + ca * 56 - px * 11, cy + sa * 56 - py * 11)], fill=255)
        d.ellipse((cx - 42, cy - 20, cx - 22, cy), fill=255)
        d.ellipse((cx + 22, cy, cx + 42, cy + 20), fill=255)
    elif jid == 5:  # ThornsOfAgony: Radiating 8-thorn bramble crown + inner thorn ring
        for i in range(8):
            a = i * (math.pi / 4)
            ca, sa = math.cos(a), math.sin(a)
            px, py = -sa, ca
            d.polygon([(cx + ca * 96, cy + sa * 96),
                       (cx + ca * 38 + px * 13, cy + sa * 38 + py * 13),
                       (cx + ca * 38 - px * 13, cy + sa * 38 - py * 13)], fill=255)
        d.ellipse((cx - 46, cy - 46, cx + 46, cy + 46), outline=255, width=14)
        d.ellipse((cx - 16, cy - 16, cx + 16, cy + 16), fill=255)
    elif jid == 6:  # QuickBind: Blooming 5-petal sacred lotus + vitality drop
        for ang in [-0.95, -0.48, 0.0, 0.48, 0.95]:
            ca, sa = math.sin(ang), -math.cos(ang)
            px, py = -sa, ca
            l = 86 if ang == 0 else (76 if abs(ang) < 0.7 else 62)
            base = (cx, cy + 48)
            tip = (cx + ca * l, cy + 48 + sa * l)
            mid = (cx + ca * l * 0.55, cy + 48 + sa * l * 0.55)
            d.polygon([base, (mid[0] + px * 18, mid[1] + py * 18), tip, (mid[0] - px * 18, mid[1] - py * 18)], fill=255)
        draw_tapered_arc(d, cx, cy + 20, 74, 0.25, math.pi - 0.25, 6, 16, 6)
    elif jid == 7:  # ShamanStone: Faceted astral diamond prism + 8-point star crown
        d.polygon(reg_poly(cx, cy, 86, 86, 4, 0.0), outline=255, width=14)
        d.polygon(reg_poly(cx, cy, 52, 52, 4, math.pi * 0.25), outline=255, width=10)
        d.polygon(reg_poly(cx, cy, 26, 26, 4, 0.0), fill=255)
        for i in range(4):
            a = i * math.pi / 2 + math.pi / 4
            d.line([(cx + math.cos(a) * 52, cy + math.sin(a) * 52),
                    (cx + math.cos(a) * 86, cy + math.sin(a) * 86)], fill=255, width=10)
    elif jid == 8:  # SoulCatcher: Spiraling spirit vortex drawing soul droplets inward
        for k in range(3):
            b = k * (2 * math.pi / 3)
            draw_tapered_arc(d, cx, cy, 78, b, b + 1.55, 5, 18, 4)
            draw_tapered_arc(d, cx, cy, 46, b + 0.65, b + 2.0, 4, 14, 3)
        d.ellipse((cx - 18, cy - 18, cx + 18, cy + 18), fill=255)
    elif jid == 9:  # UnbreakableHeart: Imperial armored longevity heart-shield
        d.polygon([(cx, cy - 82), (cx + 76, cy - 42), (cx + 62, cy + 38), (cx, cy + 88),
                   (cx - 62, cy + 38), (cx - 76, cy - 42)], outline=255, width=14)
        # Longevity Daoist cross + inner heart gem
        d.line([(cx, cy - 56), (cx, cy + 58)], fill=255, width=14)
        d.line([(cx - 46, cy - 12), (cx + 46, cy - 12)], fill=255, width=14)
        d.line([(cx - 32, cy + 24), (cx + 32, cy + 24)], fill=255, width=12)
    elif jid == 10:  # ReviveBead: Radiant phoenix pearl suspended above a crescent lotus altar
        d.ellipse((cx - 34, cy - 56, cx + 34, cy + 12), fill=255)
        d.ellipse((cx - 16, cy - 38, cx + 16, cy - 6), fill=0)
        d.ellipse((cx - 8, cy - 30, cx + 8, cy - 14), fill=255)
        draw_tapered_arc(d, cx, cy - 2, 76, 0.25, math.pi - 0.25, 6, 22, 6)
        d.line([(cx - 48, cy + 80), (cx + 48, cy + 80)], fill=255, width=14)
    elif jid == 11:  # LastStand: Blazing crimson spear-flame erupting upward!
        d.polygon([(cx, cy - 92), (cx + 58, cy + 44), (cx + 22, cy + 26), (cx, cy + 86),
                   (cx - 22, cy + 26), (cx - 58, cy + 44)], fill=255)
        d.polygon([(cx, cy - 34), (cx + 18, cy + 18), (cx, cy + 46), (cx - 18, cy + 18)], fill=0)
        d.line([(cx - 70, cy + 62), (cx + 70, cy + 62)], fill=255, width=12)
    elif jid == 12:  # StasisJade: Crystalline Taoist hourglass sealed by twin bars
        d.line([(cx - 64, cy - 72), (cx + 64, cy - 72)], fill=255, width=16)
        d.line([(cx - 64, cy + 72), (cx + 64, cy + 72)], fill=255, width=16)
        d.polygon([(cx - 54, cy - 66), (cx + 54, cy - 66), (cx, cy)], outline=255, width=12)
        d.polygon([(cx - 54, cy + 66), (cx + 54, cy + 66), (cx, cy)], outline=255, width=12)
        d.polygon(reg_poly(cx, cy, 22, 22, 4, 0.0), fill=255)
    elif jid == 13:  # SkyDancer: Layered soaring twin celestial crane-wings!
        for side in [-1, 1]:
            draw_tapered_curve(d, [(cx + side * 10, cy + 42), (cx + side * 52, cy - 52), (cx + side * 94, cy - 26)], 10, 24, 6)
            draw_tapered_curve(d, [(cx + side * 12, cy + 62), (cx + side * 46, cy - 8), (cx + side * 80, cy + 18)], 8, 18, 4)
        d.line([(cx, cy - 66), (cx, cy + 72)], fill=255, width=12)
        d.polygon([(cx, cy - 84), (cx - 16, cy - 52), (cx + 16, cy - 52)], fill=255)
    elif jid == 14:  # BreatherJade: Vitality droplet ringed by cyclical Qi aura!
        d.polygon([(cx, cy - 66), (cx + 38, cy + 10), (cx, cy + 44), (cx - 38, cy + 10)], fill=255)
        d.ellipse((cx - 36, cy - 10, cx + 36, cy + 54), fill=255)
        d.line([(cx, cy - 4), (cx, cy + 34)], fill=0, width=10)
        d.line([(cx - 18, cy + 15), (cx + 18, cy + 15)], fill=0, width=10)
        draw_tapered_arc(d, cx, cy + 2, 82, -2.5, -0.65, 5, 14, 5)
        draw_tapered_arc(d, cx, cy + 2, 82, 0.65, 2.5, 5, 14, 5)
    else:  # 15 Windstrider: Swift triple gale-arrow wind streaks!
        draw_tapered_curve(d, [(cx - 82, cy - 44), (cx + 58, cy - 44)], 6, 16, 12)
        draw_tapered_curve(d, [(cx - 64, cy), (cx + 76, cy)], 8, 18, 14)
        draw_tapered_curve(d, [(cx - 82, cy + 44), (cx + 48, cy + 44)], 6, 16, 12)
        d.polygon([(cx + 96, cy), (cx + 40, cy - 48), (cx + 56, cy), (cx + 40, cy + 48)], fill=255)

    return to_mask(img)


def make_jade_icon(jid: int) -> np.ndarray:
    """
    Renders a realistic Nine-Sols semi-translucent glazed crystal-jade 3D octagonal keycap:
      - Semi-translucent extruded 3D crystal skirt facets (alpha ~0.76..0.90) with internal caustic
        refraction and visible inner bottom-edge crystal depth, allowing backlit glow & pins to shine through!
      - Tilted translucent top octagonal crystal face with internal depth refraction, frosty specular
        chamfer rim, diagonal glossy glass sheen, and luminous etched Taoist ancient seal!
      - Sculpted 3D brushed champagne-gold side clasps gripping the crystal flanks!
    """
    dark_c, bright_c, hi_c = JADE_PALETTES[jid]
    c_dark = np.array(dark_c, dtype=np.float32)
    c_mid  = np.array(bright_c, dtype=np.float32)
    c_hi   = np.array(hi_c, dtype=np.float32)
    c_ice  = np.array([0.94, 0.98, 1.00], dtype=np.float32)

    c = new_canvas()
    oct_rot = math.pi / 8.0
    top_cy = CY - 38.0
    rx, ry = 180.0, 132.0
    dz = 78.0

    top_pts = reg_poly(CX, top_cy, rx, ry, 8, oct_rot)
    bot_pts = [(x, y + dz) for (x, y) in top_pts]
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)

    # 1. Sculpted 3D Brushed Champagne-Gold Side Mounting Clasps (gripping the crystal left & right flanks)
    ear_img, ed = pil_mask_canvas()
    ed.polygon([
        (top_pts[4][0] - 24, top_pts[4][1] - 4),
        (top_pts[4][0] + 10, top_pts[4][1] - 4),
        (top_pts[3][0] + 10, top_pts[3][1] + dz * 0.72),
        (top_pts[3][0] - 24, top_pts[3][1] + dz * 0.58),
    ], fill=255)
    ed.polygon([
        (top_pts[7][0] - 10, top_pts[7][1] - 4),
        (top_pts[7][0] + 24, top_pts[7][1] - 4),
        (top_pts[0][0] + 24, top_pts[0][1] + dz * 0.58),
        (top_pts[0][0] - 10, top_pts[0][1] + dz * 0.72),
    ], fill=255)
    ear_layer = shade_metallic_mask(
        to_mask(ear_img), (1.00, 0.95, 0.70), (0.64, 0.48, 0.22),
        bevel_px=11.0, outline_col=(0.04, 0.05, 0.08, 0.88), outline_px=3.5
    )
    c = alpha_over(c, ear_layer)

    # 2. Translucent 3D Extruded Crystal Front Skirt (3 angled glassy facets with realistic semi-transparency!)
    skirt_facets = [
        ([top_pts[3], top_pts[2], bot_pts[2], bot_pts[3]], 0.84, 0.62, 0.84),  # Left-front catches bright light
        ([top_pts[2], top_pts[1], bot_pts[1], bot_pts[2]], 0.74, 0.56, 0.79),  # Center-front clearest glass window
        ([top_pts[1], top_pts[0], bot_pts[0], bot_pts[1]], 0.50, 0.36, 0.86),  # Right-front deep shadowed crystal
    ]
    for quad, shade_top, shade_bot, base_alpha in skirt_facets:
        f_img, fd = pil_mask_canvas()
        fd.polygon(quad, fill=255)
        fm = to_mask(f_img)
        v_t = np.clip((yy - (top_cy + ry * 0.32)) / max(dz, 1.0), 0.0, 1.0)
        # Translucent crystal picks up internal bright caustic bounce near the bottom rim!
        bottom_caustic = np.exp(-(((1.0 - v_t) / 0.26) ** 2)) * 0.34
        f_col_top = c_mid * shade_top + c_hi * (0.20 * shade_top)
        f_col_bot = c_dark * shade_bot + c_mid * 0.24
        rgb = f_col_top * (1.0 - v_t[..., None]) + f_col_bot * v_t[..., None]
        rgb = rgb + (c_hi * 0.72 + c_ice * 0.28) * bottom_caustic[..., None]
        # Vertical glassy internal refraction bands (makes crystal wall look genuinely translucent!)
        refract1 = np.exp(-((xx - (CX - 34.0)) / 18.0) ** 2) * 0.26
        refract2 = np.exp(-((xx - (CX + 26.0)) / 12.0) ** 2) * 0.16
        rgb = np.clip(rgb + c_ice * (refract1 + refract2)[..., None] * (1.0 - 0.35 * v_t[..., None]), 0.0, 1.0)
        # Fresnel-style alpha: clearer in center of facet, denser near top/bottom refractive lips
        facet_a = base_alpha + 0.12 * np.abs(v_t - 0.5) * 2.0
        layer = np.zeros((S, S, 4), dtype=np.float32)
        layer[..., :3] = rgb
        layer[..., 3] = fm * np.clip(facet_a, 0.0, 0.96)
        c = alpha_over(c, layer)

    # Crisp icy-glass bevel creases along vertical crystal corners & glowing bottom rim
    edge_img, egd = pil_mask_canvas()
    for p_a, p_b in [(top_pts[3], bot_pts[3]), (top_pts[2], bot_pts[2]),
                     (top_pts[1], bot_pts[1]), (top_pts[0], bot_pts[0]),
                     (bot_pts[3], bot_pts[2]), (bot_pts[2], bot_pts[1]), (bot_pts[1], bot_pts[0])]:
        egd.line([p_a, p_b], fill=255, width=4)
    eg_m = to_mask(edge_img)
    eg_layer = np.zeros((S, S, 4), dtype=np.float32)
    eg_layer[..., :3] = np.clip(c_hi * 0.65 + c_ice * 0.35, 0.0, 1.0)
    eg_layer[..., 3] = eg_m * 0.76
    c = alpha_over(c, eg_layer)

    # 3. Tilted 3D Top Octagonal Translucent Glazed Jade Face!
    stone_img, sd = pil_mask_canvas()
    sd.polygon(top_pts, fill=255)
    stone_m = to_mask(stone_img)

    dist = distance_transform_edt(stone_m > 0.5).astype(np.float32)
    bevel_h = np.clip(dist / 30.0, 0.0, 1.0)
    bevel_smooth = gaussian_filter(np.sin(bevel_h * math.pi * 0.5), sigma=2.0)
    gx = sobel(bevel_smooth, axis=1)
    gy = sobel(bevel_smooth, axis=0)
    nlen = np.sqrt(gx * gx + gy * gy + 0.58 * 0.58)
    nx, ny, nz = -gx / nlen, -gy / nlen, 0.58 / nlen
    ndotl = np.clip(nx * (-0.56) + ny * (-0.64) + nz * 0.52, 0.0, 1.0)
    spec = np.power(np.clip(nx * (-0.38) + ny * (-0.46) + nz * 0.80, 0.0, 1.0), 16.0)

    r_norm = np.sqrt(((xx - CX) / rx) ** 2 + ((yy - top_cy) / ry) ** 2)
    # Subsurface translucent glow: luminous crystalline center + refracted translucent frosted outer chamfer!
    core_glow = np.clip(1.0 - r_norm * 0.86, 0.0, 1.0) ** 1.25
    # Simulated internal lower-bevel refraction echo shifted down by +14px (gives real crystal thickness!)
    inner_floor_img, ifd = pil_mask_canvas()
    ifd.polygon(reg_poly(CX, top_cy + 14.0, rx * 0.70, ry * 0.66, 8, oct_rot), outline=255, width=8)
    inner_echo = gaussian_filter(to_mask(inner_floor_img), sigma=3.5) * stone_m

    # Diagonal glossy glass reflection sweep across top surface
    sheen1 = np.exp(-(((xx - CX) * 0.58 + (yy - top_cy) * 0.82 + 66.0) / 36.0) ** 2) * 0.34
    sheen2 = np.exp(-(((xx - CX) * 0.58 + (yy - top_cy) * 0.82 - 58.0) / 22.0) ** 2) * 0.14

    jade_rgb = c_dark * (1.0 - core_glow[..., None]) + c_mid * core_glow[..., None]
    jade_rgb = jade_rgb * (0.62 + 0.54 * ndotl[..., None])
    jade_rgb = jade_rgb + (c_hi * 0.6 + c_ice * 0.4) * (spec[..., None] * 0.66 + (sheen1 + sheen2)[..., None])
    jade_rgb = jade_rgb + c_hi * (inner_echo[..., None] * 0.24)

    # Frosted outer bevel facet ring (iconic Nine-Sols glassy chamfer catching sky light!)
    bevel_band = np.clip(1.0 - dist / 26.0, 0.0, 1.0) * stone_m
    jade_rgb = np.clip(jade_rgb + (c_hi * 0.55 + c_ice * 0.45) * (bevel_band[..., None] * 0.26), 0.0, 1.0)

    # Inner recessed octagonal chamfer groove
    groove_img, gd_draw = pil_mask_canvas()
    gd_draw.polygon(reg_poly(CX, top_cy, rx * 0.78, ry * 0.78, 8, oct_rot), outline=255, width=5)
    groove_m = gaussian_filter(to_mask(groove_img), sigma=1.1)
    jade_rgb = np.clip(jade_rgb * (1.0 - groove_m[..., None] * 0.24) + c_ice * (groove_m[..., None] * 0.30), 0.0, 1.0)

    # Razor-bright icy specular top-edge chamfer
    rim_img, rd_draw = pil_mask_canvas()
    rd_draw.polygon(top_pts, outline=255, width=6)
    rim_m = to_mask(rim_img)
    jade_rgb = np.clip(jade_rgb * (1.0 - rim_m[..., None] * 0.18) + (c_hi * 0.45 + c_ice * 0.55) * (rim_m[..., None] * 0.90), 0.0, 1.0)

    # Semi-translucent top glass alpha (0.86 near translucent chamfer, 0.95 near dense center & crisp rim)
    top_alpha = stone_m * np.clip(0.86 + 0.09 * core_glow + 0.12 * rim_m, 0.0, 0.97)
    stone_layer = np.zeros((S, S, 4), dtype=np.float32)
    stone_layer[..., :3] = np.clip(jade_rgb, 0.0, 1.0)
    stone_layer[..., 3] = top_alpha
    c = alpha_over(c, stone_layer)

    # 4. Perspective-Foreshortened 3D Luminous Carved Ancient Seal suspended inside the translucent Jade!
    raw_seal = draw_jade_seal_mask(jid)
    seal_pil = Image.fromarray(np.clip(raw_seal * 255.0, 0, 255).astype(np.uint8), mode="L")
    squash_h = int(round(S * 0.74))
    seal_squashed = seal_pil.resize((S, squash_h), Image.Resampling.LANCZOS)
    persp_pil = Image.new("L", (S, S), 0)
    y_paste = int(round(top_cy - (CY - 8) * 0.74))
    persp_pil.paste(seal_squashed, (0, y_paste))
    seal_m = to_mask(persp_pil) * stone_m

    # Internal parallax shadow (+4, +7) cast slightly deeper inside the translucent stone!
    sh = np.roll(np.roll(seal_m, 7, axis=0), 4, axis=1)
    sh_layer = np.zeros((S, S, 4), dtype=np.float32)
    sh_layer[..., :3] = c_dark * 0.22
    sh_layer[..., 3] = gaussian_filter(sh, sigma=2.2) * 0.74 * stone_m
    c = alpha_over(c, sh_layer)
    c = add_glow(c, seal_m, c_hi, sigma=10.0, strength=0.52)
    seal_layer = shade_metallic_mask(seal_m, (1.0, 1.0, 0.99), c_hi, bevel_px=4.5)
    c = alpha_over(c, seal_layer)
    return c


# =========================================================================
# ENGRAVED PADLOCK SEAL (Cell 37)
# =========================================================================

def make_lock_seal() -> np.ndarray:
    p_img, pd = pil_mask_canvas()
    s_img, sd = pil_mask_canvas()
    # Shackle arch
    sd.arc((CX - 84, CY - 164, CX + 84, CY + 4), start=180, end=360, fill=255, width=28)
    sd.rectangle((CX - 84, CY - 84, CX - 56, CY - 20), fill=255)
    sd.rectangle((CX + 56, CY - 84, CX + 84, CY - 20), fill=255)
    # Ornate octagonal lock body
    pd.polygon(reg_poly(CX, CY + 56, 118, 108, 8, math.pi / 8), fill=255)
    # Keyhole cutout
    pd.ellipse((CX - 26, CY + 20, CX + 26, CY + 72), fill=0)
    pd.polygon([(CX - 14, CY + 56), (CX + 14, CY + 56), (CX + 22, CY + 114), (CX - 22, CY + 114)], fill=0)
    return compose_skill_icon(to_mask(p_img), to_mask(s_img),
                              ((0.86, 0.92, 0.98), (0.46, 0.56, 0.72)),
                              ((0.68, 0.78, 0.92), (0.34, 0.42, 0.56)),
                              (0.55, 0.74, 0.96), [(CX, CY + 44, 24)])


def main():
    atlas = Image.new("RGBA", (COLS * CELL_OUT, ROWS * CELL_OUT), (0, 0, 0, 0))

    def paste_cell(idx: int, arr: np.ndarray):
        u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
        im = Image.fromarray(u8, mode="RGBA").resize((CELL_OUT, CELL_OUT), Image.Resampling.LANCZOS)
        col = idx % COLS
        row = idx // COLS
        atlas.paste(im, (col * CELL_OUT, row * CELL_OUT))

    print("Generating 18 Luminous Active Skill Icons (cells 0..17)...")
    for i in range(18):
        ox, oy = SKILL_OPTICAL_OFFSETS.get(i, (0.0, 0.0))
        paste_cell(i, optical_shift(make_skill_icon(i), ox, oy))

    print("Generating 16 Carved Nine-Sols Octagonal Jade Medallions (cells 18..33)...")
    for j in range(16):
        paste_cell(18 + j, make_jade_icon(j))

    print("Generating Engraved Lock Seal (cell 37)...")
    paste_cell(37, optical_shift(make_lock_seal(), *LOCK_OPTICAL_OFFSET))

    out_path = os.path.join(os.path.dirname(__file__), "..", "app", "src", "main", "assets", "textures", "icons_atlas.png")
    out_path = os.path.abspath(out_path)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    atlas.save(out_path, optimize=True)
    size_kb = os.path.getsize(out_path) / 1024.0
    print(f"Saved {out_path} ({atlas.size[0]}x{atlas.size[1]}, {size_kb:.1f} KB)")


if __name__ == "__main__":
    main()
