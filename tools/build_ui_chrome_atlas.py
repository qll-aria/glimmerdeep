#!/usr/bin/env python3
"""
High-Craft UI Chrome & Ornament Atlas Builder for GLIMMERDEEP (《萤渊》).
Combines painted illustrations (tools/ui_sources/) with 4x/2x supersampled sculpted
3D metallic/ivory relief artwork into:
  1. app/src/main/assets/textures/ui_chrome_atlas.png  (2048x1408 RGBA8)
  2. app/src/main/cpp/ui_chrome_data.h                 (exact UV rects & 9-slice metadata)
"""
import math
import os
from collections import deque
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import distance_transform_edt, gaussian_filter, sobel

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "tools", "ui_sources")
OUT_ATLAS = os.path.join(ROOT, "app", "src", "main", "assets", "textures", "ui_chrome_atlas.png")
OUT_HEADER = os.path.join(ROOT, "app", "src", "main", "cpp", "ui_chrome_data.h")

ATLAS_W = 2048
ATLAS_H = 1408


# =========================================================================
# CORE SCULPTING, BEZIER CALLIGRAPHY & ALPHA EXTRACTION UTILITIES
# =========================================================================

def eval_bezier(p0, p1, p2, p3, steps=96):
    t = np.linspace(0.0, 1.0, steps)
    u = 1.0 - t
    pts = (
        (u**3)[:, None] * np.array(p0)
        + (3 * u**2 * t)[:, None] * np.array(p1)
        + (3 * u * t**2)[:, None] * np.array(p2)
        + (t**3)[:, None] * np.array(p3)
    )
    return pts, t


def stamp_tapered_bezier(mask_canvas, p0, p1, p2, p3, w_start, w_mid, w_end, steps=120):
    """Draws a silky anti-aliased calligraphic tapered cubic Bezier onto a float 0..1 mask."""
    h, w = mask_canvas.shape
    pts, ts = eval_bezier(p0, p1, p2, p3, steps=steps)
    # Smooth quadratic width profile across t in [0, 1]
    widths = (1.0 - ts) ** 2 * w_start + 2.0 * (1.0 - ts) * ts * w_mid + (ts ** 2) * w_end
    for (x, y), rad in zip(pts, widths):
        if rad <= 0.15:
            continue
        r_int = int(math.ceil(rad + 1.5))
        x0 = max(0, int(math.floor(x)) - r_int)
        x1 = min(w, int(math.ceil(x)) + r_int + 1)
        y0 = max(0, int(math.floor(y)) - r_int)
        y1 = min(h, int(math.ceil(y)) + r_int + 1)
        if x1 <= x0 or y1 <= y0:
            continue
        yy, xx = np.ogrid[y0:y1, x0:x1]
        dist = np.sqrt((xx - x) ** 2 + (yy - y) ** 2)
        cov = np.clip(rad + 0.75 - dist, 0.0, 1.0)
        np.maximum(mask_canvas[y0:y1, x0:x1], cov, out=mask_canvas[y0:y1, x0:x1])


def stamp_leaf_petal(mask_canvas, base, tip, width, curve=0.0):
    """Draws a graceful pointed Silksong botanical leaf/petal from base to tip."""
    b = np.array(base, dtype=np.float64)
    t_pt = np.array(tip, dtype=np.float64)
    v = t_pt - b
    length = np.linalg.norm(v)
    if length < 1.0:
        return
    u_dir = v / length
    n_dir = np.array([-u_dir[1], u_dir[0]])
    c1 = b + u_dir * (length * 0.35) + n_dir * (curve * length)
    c2 = b + u_dir * (length * 0.72) + n_dir * (curve * length * 0.5)
    stamp_tapered_bezier(mask_canvas, b, c1, c2, t_pt, width * 0.25, width, 0.35, steps=64)


def sculpt_metallic_relief(mask, base_rgb, hi_rgb, dark_rgb, rim_rgb,
                           bevel_px=9.0, glow_rgb=None, glow_sigma=6.0, glow_strength=0.25,
                           outline_dark=0.38):
    """
    Converts a crisp 0..1 scalar mask into a genuine 3D sculpted metallic / carved ivory
    RGBA float image using Euclidean Distance Transform + Sobel normal directional lighting.
    """
    h, w = mask.shape
    bin_m = mask > 0.35
    edt = distance_transform_edt(bin_m).astype(np.float32)
    height = np.clip(edt / max(1.0, bevel_px), 0.0, 1.0)
    # Smooth convex dome profile
    height = np.sin(height * (math.pi * 0.5)) ** 0.75
    height = gaussian_filter(height * mask, sigma=0.8)

    gx = sobel(height, axis=1)
    gy = sobel(height, axis=0)
    gz = np.full_like(height, 1.65)
    norm = np.sqrt(gx * gx + gy * gy + gz * gz) + 1e-6
    nx, ny, nz = -gx / norm, -gy / norm, gz / norm

    # Upper-left key light + subtle lower-right rim light
    l1 = np.array([-0.55, -0.68, 0.48], dtype=np.float32)
    l1 /= np.linalg.norm(l1)
    ndotl = np.clip(nx * l1[0] + ny * l1[1] + nz * l1[2], 0.0, 1.0)
    half_v = l1 + np.array([0.0, 0.0, 1.0], dtype=np.float32)
    half_v /= np.linalg.norm(half_v)
    spec = np.clip(nx * half_v[0] + ny * half_v[1] + nz * half_v[2], 0.0, 1.0) ** 14.0

    # Rim highlight along carved edges
    edge_band = np.clip(1.0 - np.abs(edt - 2.2) / 2.4, 0.0, 1.0) * mask

    base = np.array(base_rgb, dtype=np.float32)[None, None, :]
    hi = np.array(hi_rgb, dtype=np.float32)[None, None, :]
    dark = np.array(dark_rgb, dtype=np.float32)[None, None, :]
    rim = np.array(rim_rgb, dtype=np.float32)[None, None, :]

    rgb = dark * (1.0 - ndotl[..., None]) + base * (ndotl[..., None] * 0.78 + 0.22)
    rgb = rgb + (hi - base) * (spec[..., None] * 0.85) + rim * (edge_band[..., None] * 0.34)
    # Crisp dark ink contour at outermost 1.5px for instant dark-fantasy contrast
    if outline_dark > 0.0:
        outer_halo = np.clip(gaussian_filter(mask, sigma=1.4) * 1.45 - mask, 0.0, 1.0)
    else:
        outer_halo = np.zeros_like(mask)

    out = np.zeros((h, w, 4), dtype=np.float32)
    if glow_rgb is not None and glow_strength > 0.0:
        g = gaussian_filter(mask, sigma=glow_sigma) * glow_strength
        g_col = np.array(glow_rgb, dtype=np.float32)[None, None, :]
        out[..., :3] = g_col
        out[..., 3] = np.clip(g, 0.0, 1.0)

    # Composite dark ink contour
    if outline_dark > 0.0:
        oa = outer_halo * outline_dark
        out = alpha_over(out, np.dstack([np.full((h, w, 3), 0.02, dtype=np.float32), oa]))

    fg = np.dstack([np.clip(rgb, 0.0, 1.0), np.clip(mask, 0.0, 1.0)])
    out = alpha_over(out, fg)
    return out


def alpha_over(dst, src):
    """Straight-alpha Porter-Duff source-over composite (float32 HxWx4)."""
    sa = src[..., 3:4]
    da = dst[..., 3:4]
    oa = sa + da * (1.0 - sa)
    rgb = (src[..., :3] * sa + dst[..., :3] * da * (1.0 - sa)) / np.maximum(oa, 1e-6)
    return np.concatenate([np.clip(rgb, 0.0, 1.0), np.clip(oa, 0.0, 1.0)], axis=-1)


def to_pil_rgba(arr_f32):
    u8 = np.clip(arr_f32 * 255.0 + 0.5, 0, 255).astype(np.uint8)
    return Image.fromarray(u8, "RGBA")


def extract_painted_emblem(jpg_path, target_size, socket_keeps=None, cutout_thresh=14, ext_thresh=20):
    """
    Extracts a painted emblem from a pure pitch-black (#000000) background:
      1. Flood-fills exterior black background from corners (preserving dark interior recesses!)
      2. Optionally clears pitch-black interior filigree holes OUTSIDE protected socket regions
      3. Applies smooth anti-aliased edge feathering and black-defringe
      4. Crops tight to square with balanced margin and Lanczos-resizes to target_size
    """
    im = Image.open(jpg_path).convert("RGB")
    arr = np.array(im, dtype=np.float32) / 255.0
    h, w, _ = arr.shape
    maxc = arr.max(axis=-1)

    # 1. Exterior BFS flood-fill from image border
    dark_ext = maxc < (ext_thresh / 255.0)
    bg = np.zeros((h, w), dtype=bool)
    q = deque()
    for x in range(w):
        if dark_ext[0, x]:
            bg[0, x] = True; q.append((0, x))
        if dark_ext[h - 1, x]:
            bg[h - 1, x] = True; q.append((h - 1, x))
    for y in range(h):
        if dark_ext[y, 0] and not bg[y, 0]:
            bg[y, 0] = True; q.append((y, 0))
        if dark_ext[y, w - 1] and not bg[y, w - 1]:
            bg[y, w - 1] = True; q.append((y, w - 1))
    while q:
        cy, cx = q.popleft()
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            ny, nx = cy + dy, cx + dx
            if 0 <= ny < h and 0 <= nx < w and not bg[ny, nx] and dark_ext[ny, nx]:
                bg[ny, nx] = True
                q.append((ny, nx))

    # 2. Interior pure-black cutouts (e.g. gaps between ivory filigree vines) while keeping sockets opaque!
    if cutout_thresh > 0:
        yy, xx = np.mgrid[0:h, 0:w]
        protect = np.zeros((h, w), dtype=bool)
        if socket_keeps:
            for sx_n, sy_n, sr_n in socket_keeps:
                protect |= ((xx / w - sx_n) ** 2 + (yy / h - sy_n) ** 2) <= (sr_n ** 2)
        inner_holes = (maxc < (cutout_thresh / 255.0)) & (~protect)
        bg |= inner_holes

    fg = (~bg).astype(np.float32)
    # Soft anti-aliased alpha along foreground boundary + luminance ramp on near-black fringe
    fg_dist = distance_transform_edt(~bg)
    bg_dist = distance_transform_edt(bg)
    alpha = np.where(bg, 0.0, np.clip(fg_dist / 1.8, 0.0, 1.0))
    # Smooth fringe fade where pixel is very close to background and quite dark
    fringe = (fg_dist < 4.5) & (~bg)
    alpha = np.where(fringe, np.minimum(alpha, np.clip((maxc - 0.03) / 0.14, 0.0, 1.0)), alpha)
    alpha = gaussian_filter(alpha, sigma=0.65)
    alpha = np.where(bg_dist > 1.8, 0.0, alpha)

    # Un-premultiply black fringe slightly so dark edges stay luminous on dark slate UI
    rgb = arr.copy()
    semi = (alpha > 0.02) & (alpha < 0.98)
    rgb[semi] = np.clip(rgb[semi] / np.maximum(alpha[semi, None], 0.35), 0.0, 1.0)

    rgba = np.dstack([rgb, np.clip(alpha, 0.0, 1.0)])

    # Crop symmetrically to square around content bounding box
    ys, xs = np.where(alpha > 0.12)
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    cx = (x0 + x1) * 0.5
    cy = (y0 + y1) * 0.5
    side = max(x1 - x0, y1 - y0) * 1.06
    sx0 = max(0, int(round(cx - side * 0.5)))
    sy0 = max(0, int(round(cy - side * 0.5)))
    sx1 = min(w, int(round(cx + side * 0.5)))
    sy1 = min(h, int(round(cy + side * 0.5)))

    crop_img = to_pil_rgba(rgba[sy0:sy1, sx0:sx1])
    # Center inside exact square
    sq_side = max(crop_img.width, crop_img.height)
    sq = Image.new("RGBA", (sq_side, sq_side), (0, 0, 0, 0))
    sq.paste(crop_img, ((sq_side - crop_img.width) // 2, (sq_side - crop_img.height) // 2))
    return sq.resize((target_size, target_size), Image.LANCZOS)


def inlay_crest_gems(img_rgba, gem_specs):
    """
    Replaces empty circular skill sockets in a painted Crest with sculpted luminous cabochon
    gems/pearls shaded to harmonize organically with the surrounding painted metalwork.
    gem_specs: list of (nx, ny, nr, core_rgb, mid_rgb, dark_rgb, rim_rgb)
    """
    arr = np.array(img_rgba, dtype=np.float32) / 255.0
    h, w, _ = arr.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    for nx, ny, nr, core_rgb, mid_rgb, dark_rgb, rim_rgb in gem_specs:
        gx, gy, gr = nx * w, ny * h, nr * w
        dx = (xx - gx) / gr
        dy = (yy - gy) / gr
        r = np.sqrt(dx * dx + dy * dy)
        in_gem = np.clip((1.02 - r) * 18.0, 0.0, 1.0)
        if not np.any(in_gem > 0.01):
            continue
        # Smooth spherical dome normal for believable cabochon jewel lighting (upper-left key light)
        nz = np.sqrt(np.clip(1.0 - np.minimum(r, 1.0) ** 2, 0.0, 1.0))
        ndotl = np.clip(-0.48 * dx - 0.56 * dy + 0.67 * nz, 0.0, 1.0)
        # Inner caustic glow biased toward lower-right translucent rim
        caustic = np.exp(-(((dx - 0.24) ** 2 + (dy - 0.28) ** 2) / 0.26)) * 0.55 * (r < 0.92)
        # Crisp glossy upper-left specular highlight catchlight
        spec = np.exp(-(((dx + 0.34) ** 2 + (dy + 0.36) ** 2) / 0.055)) * 0.92
        spec2 = np.exp(-(((dx + 0.16) ** 2 + (dy + 0.18) ** 2) / 0.14)) * 0.32
        # Delicate rim occlusion right inside the painted metal bezel
        rim_ao = np.clip(1.0 - np.maximum(0.0, (r - 0.72) / 0.28) ** 1.6, 0.25, 1.0)

        c_core = np.array(core_rgb, np.float32)[None, None, :]
        c_mid  = np.array(mid_rgb, np.float32)[None, None, :]
        c_dark = np.array(dark_rgb, np.float32)[None, None, :]
        c_rim  = np.array(rim_rgb, np.float32)[None, None, :]

        rgb = (c_dark * (1.0 - ndotl[..., None]) + c_mid * ndotl[..., None]) * rim_ao[..., None]
        rgb = rgb + c_core * caustic[..., None] + c_rim * (spec[..., None] + spec2[..., None])
        gem_layer = np.dstack([np.clip(rgb, 0.0, 1.0), in_gem])
        arr = alpha_over(arr, gem_layer)
    return to_pil_rgba(arr)


def extract_luminous_ring(jpg_path, target_size):
    """
    Extracts the Ori-2 luminous astrolabe ring from pitch-black with silky additive-friendly alpha,
    then applies measured sub-pixel centering so the 6-orb ring is 100.0% geometrically concentric!
    """
    im = Image.open(jpg_path).convert("RGB")
    arr = np.array(im, dtype=np.float32) / 255.0
    h, w, _ = arr.shape
    maxc = arr.max(axis=-1)
    # Luminance-derived soft alpha so delicate starlight glow fades seamlessly to 0
    alpha = np.clip((maxc - 0.025) / 0.58, 0.0, 1.0) ** 0.85
    # Restore true vibrant unpremultiplied luminous silver-sapphire color
    rgb = np.clip(arr / np.maximum(alpha[..., None], 0.18), 0.0, 1.0)
    rgba = np.dstack([rgb, alpha])

    ys, xs = np.where(alpha > 0.08)
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    side = max(x1 - x0, y1 - y0) * 1.05
    sx0 = max(0, int(round(cx - side * 0.5)))
    sy0 = max(0, int(round(cy - side * 0.5)))
    sx1 = min(w, int(round(cx + side * 0.5)))
    sy1 = min(h, int(round(cy + side * 0.5)))

    crop_img = to_pil_rgba(rgba[sy0:sy1, sx0:sx1])
    sq_side = max(crop_img.width, crop_img.height)
    sq = Image.new("RGBA", (sq_side, sq_side), (0, 0, 0, 0))
    sq.paste(crop_img, ((sq_side - crop_img.width) // 2, (sq_side - crop_img.height) // 2))
    resized = sq.resize((target_size, target_size), Image.LANCZOS)
    # Sub-pixel centering: measured ring center in 640px canvas was (337.5, 302.0) -> shift (-17.5, +18.0)
    scale = target_size / 640.0
    shift_x = 17.5 * scale
    shift_y = -18.0 * scale
    return resized.transform(
        (target_size, target_size),
        Image.AFFINE,
        (1.0, 0.0, shift_x, 0.0, 1.0, shift_y),
        resample=Image.BICUBIC,
    )


# =========================================================================
# 4x/2x SUPERSAMPLED HIGH-CRAFT PROCEDURAL ARTWORK GENERATORS
# =========================================================================

def build_crest_astral(astrolabe_pil, out_size=480):
    """
    Pure, 100%-Symmetrical Ori-2 Celestial Starlight Crest (ZERO skill sockets!):
      - Perfectly centered painted luminous astrolabe ring halo
      - Graceful 8-fold carved silver-ivory crescent filigree & Spirit Lotus scrollwork
      - Slender split-faceted 8-point celestial platinum-sapphire starlight blades
      - Radiant Ori Spirit-Light pearl core cradled inside an ornate crescent crown
    """
    S = out_size * 2  # 960x960 supersampled!
    cx = cy = S * 0.5
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    rr = np.sqrt(dx * dx + dy * dy)

    canvas = np.zeros((S, S, 4), dtype=np.float32)

    # 1. Soft atmospheric starlight nebula glow (strictly radial & symmetrical)
    aura = np.exp(-((rr / (S * 0.28)) ** 2)) * 0.34
    canvas = alpha_over(canvas, np.dstack([
        np.full((S, S), 0.24, np.float32),
        np.full((S, S), 0.72, np.float32),
        np.full((S, S), 1.00, np.float32),
        aura,
    ]))

    # 2. Perfectly centered painted Astrolabe halo ring!
    ring_sz = int(S * 0.88)
    ring_scaled = astrolabe_pil.resize((ring_sz, ring_sz), Image.LANCZOS)
    ring_pad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ring_pad.paste(ring_scaled, ((S - ring_sz) // 2, (S - ring_sz) // 2))
    ring_arr = np.array(ring_pad, dtype=np.float32) / 255.0
    ring_arr[..., 3] *= 0.92
    canvas = alpha_over(canvas, ring_arr)

    # 3. Delicate 8-fold carved moon-silver crescent filigree & interwoven lotus petals
    fili_m = np.zeros((S, S), dtype=np.float32)
    np.maximum(fili_m, np.clip(4.6 - np.abs(rr - S * 0.268), 0.0, 1.0), out=fili_m)
    np.maximum(fili_m, np.clip(3.2 - np.abs(rr - S * 0.172), 0.0, 1.0), out=fili_m)

    for k in range(8):
        a0 = -math.pi * 0.5 + k * (math.pi * 0.25)
        a1 = a0 + math.pi * 0.25
        am = (a0 + a1) * 0.5
        # Interlocking Gothic-Ori pointed lotus arch between adjacent octants
        p0 = (cx + math.cos(a0) * S * 0.172, cy + math.sin(a0) * S * 0.172)
        p3 = (cx + math.cos(a1) * S * 0.172, cy + math.sin(a1) * S * 0.172)
        c1 = (cx + math.cos(a0 + 0.12) * S * 0.305, cy + math.sin(a0 + 0.12) * S * 0.305)
        c2 = (cx + math.cos(a1 - 0.12) * S * 0.305, cy + math.sin(a1 - 0.12) * S * 0.305)
        stamp_tapered_bezier(fili_m, p0, c1, c2, p3, 3.6, 5.4, 3.6, steps=64)
        # Symmetrical curled crescent tendrils framing each diagonal
        for sgn in (-1.0, 1.0):
            t0 = (cx + math.cos(am) * S * 0.178, cy + math.sin(am) * S * 0.178)
            t1 = (cx + math.cos(am + sgn * 0.18) * S * 0.235, cy + math.sin(am + sgn * 0.18) * S * 0.235)
            t2 = (cx + math.cos(am + sgn * 0.24) * S * 0.295, cy + math.sin(am + sgn * 0.24) * S * 0.295)
            t3 = (cx + math.cos(am + sgn * 0.10) * S * 0.322, cy + math.sin(am + sgn * 0.10) * S * 0.322)
            stamp_tapered_bezier(fili_m, t0, t1, t2, t3, 3.2, 4.0, 0.9, steps=48)
        # Graceful pointed celestial leaf bud along outer ring
        stamp_leaf_petal(
            fili_m,
            (cx + math.cos(am) * S * 0.225, cy + math.sin(am) * S * 0.225),
            (cx + math.cos(am) * S * 0.340, cy + math.sin(am) * S * 0.340),
            9.5, curve=0.0,
        )

    fili_sc = sculpt_metallic_relief(
        fili_m,
        base_rgb=(0.78, 0.89, 0.98),
        hi_rgb=(1.00, 1.00, 1.00),
        dark_rgb=(0.20, 0.35, 0.56),
        rim_rgb=(0.76, 0.97, 1.00),
        bevel_px=6.5,
        glow_rgb=(0.34, 0.84, 1.00),
        glow_sigma=9.0,
        glow_strength=0.30,
        outline_dark=0.68,
    )
    canvas = alpha_over(canvas, fili_sc)

    # 4. Slender tapered split-faceted 8-point Celestial Starlight Lances (graceful, NOT chunky!)
    def add_star_lances(angles, r_start, r_tip, w_base, col_lit, col_shd, edge_col):
        nonlocal canvas
        for a in angles:
            ca, sa = math.cos(-a), math.sin(-a)
            lx = dx * ca - dy * sa
            ly = dx * sa + dy * ca
            in_len = (lx >= r_start) & (lx <= r_tip)
            t_r = np.clip((lx - r_start) / max(1.0, (r_tip - r_start)), 0.0, 1.0)
            # Graceful concave needle-blade silhouette (like an Ori starlight compass spear)
            hw = w_base * np.where(t_r < 0.18, 0.40 + 0.60 * (t_r / 0.18), (1.0 - (t_r - 0.18) / 0.82) ** 1.38)
            m = np.clip(hw - np.abs(ly) + 0.85, 0.0, 1.0) * in_len
            if not np.any(m > 0.01):
                continue
            is_lit = (ly >= 0.0).astype(np.float32)
            ridge = np.exp(-((ly / np.maximum(hw * 0.22, 1.2)) ** 2)) * 0.34
            rim = np.clip(1.0 - (hw - np.abs(ly)) / 3.0, 0.0, 1.0) * 0.42
            cl = np.array(col_lit, np.float32)[None, None, :]
            cd = np.array(col_shd, np.float32)[None, None, :]
            ec = np.array(edge_col, np.float32)[None, None, :]
            grad = 0.76 + 0.32 * t_r[..., None]
            rgb = (cl * is_lit[..., None] + cd * (1.0 - is_lit[..., None])) * grad + ridge[..., None] + ec * rim[..., None]
            out_a = np.clip(gaussian_filter(m, sigma=1.1) * 1.45 - m, 0.0, 1.0) * 0.72
            canvas = alpha_over(canvas, np.dstack([np.full((S, S, 3), 0.02, np.float32), out_a]))
            canvas = alpha_over(canvas, np.dstack([np.clip(rgb, 0.0, 1.0), m]))

    # 4 Diagonal sapphire-platinum rays
    add_star_lances(
        [math.pi * 0.25 + i * math.pi * 0.5 for i in range(4)],
        S * 0.09, S * 0.380, S * 0.032,
        (0.80, 0.94, 1.00), (0.20, 0.42, 0.72), (0.64, 0.94, 1.00),
    )
    # 4 Primary Cardinal slender moon-silver spears (top/bottom slightly loftier for iconic vertical poise)
    add_star_lances(
        [0.0, math.pi],
        S * 0.08, S * 0.448, S * 0.042,
        (0.96, 0.99, 1.00), (0.30, 0.58, 0.86), (0.88, 0.99, 1.00),
    )
    add_star_lances(
        [-math.pi * 0.5, math.pi * 0.5],
        S * 0.08, S * 0.472, S * 0.045,
        (0.98, 1.00, 1.00), (0.32, 0.62, 0.88), (0.92, 0.99, 1.00),
    )

    # 5. Sculpted circular silver-ivory crown bezel cradling a radiant Ori Spirit-Light Pearl Core!
    crown_m = np.clip(S * 0.118 - rr + 1.0, 0.0, 1.0) * np.clip(rr - S * 0.086 + 1.0, 0.0, 1.0)
    # 4 delicate cardinal claw prongs gripping the luminous core
    for i in range(4):
        a = -math.pi * 0.5 + i * (math.pi * 0.5)
        stamp_leaf_petal(
            crown_m,
            (cx + math.cos(a) * S * 0.128, cy + math.sin(a) * S * 0.128),
            (cx + math.cos(a) * S * 0.072, cy + math.sin(a) * S * 0.072),
            8.0, curve=0.0,
        )
    crown_sc = sculpt_metallic_relief(
        crown_m,
        base_rgb=(0.86, 0.92, 0.99),
        hi_rgb=(1.00, 1.00, 1.00),
        dark_rgb=(0.24, 0.38, 0.58),
        rim_rgb=(0.84, 0.98, 1.00),
        bevel_px=7.0,
        glow_rgb=(0.45, 0.90, 1.00),
        glow_sigma=10.0,
        glow_strength=0.40,
        outline_dark=0.72,
    )

    # Radiant Spirit Light sapphire-pearl sphere
    orb_r = S * 0.088
    rn = rr / orb_r
    orb_m = np.clip((1.02 - rn) * 20.0, 0.0, 1.0)
    nz = np.sqrt(np.clip(1.0 - np.minimum(rn, 1.0) ** 2, 0.0, 1.0))
    # Ethereal glowing Spirit-Light core: blazing white-cyan center melting into deep celestial sapphire rim
    core_white = np.exp(-((rn / 0.44) ** 2))
    mid_cyan = np.exp(-((rn / 0.85) ** 2))
    spec = np.exp(-((((dx / orb_r) + 0.30) ** 2 + ((dy / orb_r) + 0.32) ** 2) / 0.07)) * 0.85
    orb_rgb = np.dstack([
        np.clip(0.14 + 0.36 * mid_cyan + 0.65 * core_white + spec * 0.6, 0.0, 1.0),
        np.clip(0.46 + 0.44 * mid_cyan + 0.45 * core_white + spec * 0.6, 0.0, 1.0),
        np.clip(0.84 + 0.16 * mid_cyan + 0.25 * core_white + spec * 0.5, 0.0, 1.0),
    ])
    # Soft bloom radiating out of the Spirit Light core
    orb_bloom = np.exp(-((rr / (S * 0.14)) ** 2)) * 0.52
    canvas = alpha_over(canvas, np.dstack([
        np.full((S, S), 0.56, np.float32),
        np.full((S, S), 0.94, np.float32),
        np.full((S, S), 1.00, np.float32),
        orb_bloom,
    ]))
    canvas = alpha_over(canvas, np.dstack([orb_rgb, orb_m]))
    canvas = alpha_over(canvas, crown_sc)

    return to_pil_rgba(canvas).resize((out_size, out_size), Image.LANCZOS)


def build_corner_filigree(out_size=256):
    """Silksong-inspired L-shaped gothic botanical corner ornament (carved pale ivory & antique champagne-gold)."""
    S = out_size * 2  # 512x512
    mask = np.zeros((S, S), dtype=np.float32)

    # Outer crisp L-frame arms tapering smoothly from corner (38, 38)
    stamp_tapered_bezier(mask, (42, 42), (170, 38), (330, 40), (484, 42), 6.2, 4.4, 0.6)
    stamp_tapered_bezier(mask, (42, 42), (38, 170), (40, 330), (42, 484), 6.2, 4.4, 0.6)

    # Secondary inner fine hairline accent
    stamp_tapered_bezier(mask, (72, 72), (165, 62), (285, 62), (392, 62), 3.0, 2.2, 0.4)
    stamp_tapered_bezier(mask, (72, 72), (62, 165), (62, 285), (62, 392), 3.0, 2.2, 0.4)

    # Graceful S-scroll gothic curls sweeping out along top & left edges
    stamp_tapered_bezier(mask, (56, 56), (138, 52), (195, 118), (132, 134), 6.4, 5.2, 1.4)
    stamp_tapered_bezier(mask, (132, 134), (96, 142), (88, 102), (118, 96), 2.4, 2.0, 0.8)

    stamp_tapered_bezier(mask, (56, 56), (52, 138), (118, 195), (134, 132), 6.4, 5.2, 1.4)
    stamp_tapered_bezier(mask, (134, 132), (142, 96), (102, 88), (96, 118), 2.4, 2.0, 0.8)

    # Extended curling vine flourishes further along top & left
    stamp_tapered_bezier(mask, (175, 44), (242, 42), (275, 92), (228, 100), 4.4, 3.6, 1.0)
    stamp_tapered_bezier(mask, (228, 100), (204, 104), (200, 76), (222, 76), 1.8, 1.5, 0.6)

    stamp_tapered_bezier(mask, (44, 175), (42, 242), (92, 275), (100, 228), 4.4, 3.6, 1.0)
    stamp_tapered_bezier(mask, (100, 228), (104, 204), (76, 200), (76, 222), 1.8, 1.5, 0.6)

    # Fine outer tail curls
    stamp_tapered_bezier(mask, (290, 42), (344, 40), (376, 70), (350, 74), 3.0, 2.3, 0.7)
    stamp_tapered_bezier(mask, (42, 290), (40, 344), (70, 376), (74, 350), 3.0, 2.3, 0.7)

    # Pointed Silksong thorn leaves & corner diagonal blossom spear
    stamp_leaf_petal(mask, (46, 46), (112, 112), 11.0, curve=0.0)
    stamp_leaf_petal(mask, (42, 42), (18, 18), 7.5, curve=0.0)
    stamp_leaf_petal(mask, (148, 46), (190, 20), 6.2, curve=-0.12)
    stamp_leaf_petal(mask, (46, 148), (20, 190), 6.2, curve=0.12)
    stamp_leaf_petal(mask, (260, 44), (302, 24), 4.8, curve=-0.10)
    stamp_leaf_petal(mask, (44, 260), (24, 302), 4.8, curve=0.10)
    stamp_leaf_petal(mask, (112, 112), (156, 156), 6.0, curve=0.0)

    # Small corner diamond boss
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    diam = np.abs(xx - 48.0) + np.abs(yy - 48.0)
    np.maximum(mask, np.clip(18.0 - diam + 1.0, 0.0, 1.0), out=mask)

    sculpted = sculpt_metallic_relief(
        mask,
        base_rgb=(0.90, 0.87, 0.78),
        hi_rgb=(1.00, 0.99, 0.94),
        dark_rgb=(0.44, 0.39, 0.30),
        rim_rgb=(1.00, 0.94, 0.76),
        bevel_px=6.5,
        glow_rgb=(0.96, 0.88, 0.64),
        glow_sigma=7.0,
        glow_strength=0.22,
        outline_dark=0.62,
    )
    return to_pil_rgba(sculpted).resize((out_size, out_size), Image.LANCZOS)


def build_header_divider(out_w=640, out_h=96):
    """Silksong-style symmetrical horizontal filigree divider with central lotus diamond knot."""
    W, H = out_w * 2, out_h * 2  # 1280 x 192
    cx, cy = W * 0.5, H * 0.5
    mask = np.zeros((H, W), dtype=np.float32)

    for s in (-1.0, 1.0):
        # Main long tapering silk bar
        stamp_tapered_bezier(mask, (cx + s * 28, cy), (cx + s * 220, cy), (cx + s * 460, cy), (cx + s * 612, cy),
                             4.8, 3.0, 0.45, steps=160)
        # Upper & lower ornate wing scrolls flanking center
        stamp_tapered_bezier(mask, (cx + s * 16, cy - 4), (cx + s * 78, cy - 52), (cx + s * 164, cy - 44), (cx + s * 212, cy - 4),
                             5.2, 4.2, 1.2)
        stamp_tapered_bezier(mask, (cx + s * 16, cy + 4), (cx + s * 78, cy + 52), (cx + s * 164, cy + 44), (cx + s * 212, cy + 4),
                             5.2, 4.2, 1.2)
        # Inner reverse curls
        stamp_tapered_bezier(mask, (cx + s * 116, cy - 28), (cx + s * 96, cy - 64), (cx + s * 144, cy - 72), (cx + s * 150, cy - 46),
                             3.2, 2.4, 0.7)
        stamp_tapered_bezier(mask, (cx + s * 116, cy + 28), (cx + s * 96, cy + 64), (cx + s * 144, cy + 72), (cx + s * 150, cy + 46),
                             3.2, 2.4, 0.7)
        # Outer delicate tendrils
        stamp_tapered_bezier(mask, (cx + s * 238, cy), (cx + s * 305, cy - 28), (cx + s * 365, cy - 22), (cx + s * 395, cy - 3),
                             3.2, 2.4, 0.7)
        stamp_tapered_bezier(mask, (cx + s * 238, cy), (cx + s * 305, cy + 28), (cx + s * 365, cy + 22), (cx + s * 395, cy + 3),
                             3.2, 2.4, 0.7)
        # Pointed wing leaves
        stamp_leaf_petal(mask, (cx + s * 42, cy), (cx + s * 96, cy - 24), 6.5, curve=-0.10 * s)
        stamp_leaf_petal(mask, (cx + s * 42, cy), (cx + s * 96, cy + 24), 6.5, curve=0.10 * s)

    # Central carved diamond blossom
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    diam = np.abs(xx - cx) * 0.85 + np.abs(yy - cy) * 1.15
    np.maximum(mask, np.clip(34.0 - diam + 1.0, 0.0, 1.0), out=mask)
    # Recessed hollow inner diamond cutout for jewelry feel
    inner_cut = np.clip(12.0 - diam + 1.0, 0.0, 1.0)
    mask = np.clip(mask - inner_cut * 0.65, 0.0, 1.0)
    # Central pinpoint jewel
    dot = np.clip(6.5 - np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) + 1.0, 0.0, 1.0)
    np.maximum(mask, dot, out=mask)

    sculpted = sculpt_metallic_relief(
        mask,
        base_rgb=(0.92, 0.88, 0.76),
        hi_rgb=(1.00, 0.99, 0.94),
        dark_rgb=(0.45, 0.38, 0.26),
        rim_rgb=(1.00, 0.92, 0.68),
        bevel_px=6.5,
        glow_rgb=(0.98, 0.88, 0.58),
        glow_sigma=7.0,
        glow_strength=0.25,
        outline_dark=0.58,
    )
    return to_pil_rgba(sculpted).resize((out_w, out_h), Image.LANCZOS)


def build_panel_frame_9slice(out_size=384):
    """
    4x-quality 9-slice obsidian-velvet & carved antique-gold panel frame.
    Exact 64px border in 384x384 output (borderRatio = 64/384 = 1/6) so corners never distort!
    """
    S = out_size  # 384x384 exact pixel-aligned 9-slice
    B = 64
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)

    # Distance to nearest edge
    dx_edge = np.minimum(xx, S - 1 - xx)
    dy_edge = np.minimum(yy, S - 1 - yy)
    d_edge = np.minimum(dx_edge, dy_edge)
    # Chamfered octagonal corners (14px bevel cut)
    corner_cut = (dx_edge + dy_edge) - 16.0
    in_panel = np.clip(np.minimum(d_edge - 2.0, corner_cut) + 0.75, 0.0, 1.0)

    # Rich dark obsidian-indigo stone/velvet interior with subtle fine grain & vertical lighting
    rng = np.random.default_rng(4207)
    fine_noise = gaussian_filter(rng.normal(0.0, 1.0, (S, S)).astype(np.float32), sigma=1.1)
    coarse_noise = gaussian_filter(rng.normal(0.0, 1.0, (S, S)).astype(np.float32), sigma=9.0)
    grain = fine_noise * 0.010 + coarse_noise * 0.016

    v_grad = (yy / S)
    base_r = 0.032 + 0.018 * (1.0 - v_grad) + grain * 0.7
    base_g = 0.056 + 0.024 * (1.0 - v_grad) + grain * 0.9
    base_b = 0.098 + 0.036 * (1.0 - v_grad) + grain * 1.2

    # Soft inner ambient occlusion shadow along inner edge (gives recessed depth!)
    inner_ao = 1.0 - 0.34 * np.exp(-np.maximum(0.0, d_edge - 10.0) / 14.0)
    # Subtle top-edge specular sheen
    top_sheen = np.exp(-((yy - 14.0) / 10.0) ** 2) * 0.045 * (d_edge > 8.0)

    bg_rgb = np.dstack([
        np.clip(base_r * inner_ao + top_sheen * 0.85, 0.0, 1.0),
        np.clip(base_g * inner_ao + top_sheen * 0.95, 0.0, 1.0),
        np.clip(base_b * inner_ao + top_sheen * 1.00, 0.0, 1.0),
    ])
    canvas = np.dstack([bg_rgb, in_panel * 0.955])

    # Sculpted antique-gold double border + corner clasps (lives strictly inside 64px 9-slice margin!)
    border_mask = np.zeros((S, S), dtype=np.float32)
    # Outer beveled rim (3.5px thick at d=4..7.5, following chamfer!)
    rim_dist = np.minimum(d_edge, corner_cut + 2.0)
    outer_rim = np.clip(2.2 - np.abs(rim_dist - 4.8), 0.0, 1.0)
    # Inner delicate recessed hairline gold trim at d=13
    inner_rim = np.clip(1.05 - np.abs(np.minimum(d_edge, corner_cut - 5.0) - 13.0), 0.0, 1.0) * 0.75
    np.maximum(border_mask, outer_rim, out=border_mask)
    np.maximum(border_mask, inner_rim, out=border_mask)

    # Ornate carved corner brackets in all 4 corners (strictly within [0..56] so 64px slice edge stays clean!)
    for cy_f, cx_f in ((0, 0), (0, 1), (1, 0), (1, 1)):
        sx = 1.0 if cx_f == 0 else -1.0
        sy = 1.0 if cy_f == 0 else -1.0
        ox = 4.0 if cx_f == 0 else (S - 5.0)
        oy = 4.0 if cy_f == 0 else (S - 5.0)
        # Beveled L corner metal plate
        stamp_tapered_bezier(border_mask, (ox + sx * 12, oy + sy * 2), (ox + sx * 28, oy + sy * 2),
                             (ox + sx * 42, oy + sy * 2), (ox + sx * 52, oy + sy * 2), 3.2, 2.6, 0.8, steps=40)
        stamp_tapered_bezier(border_mask, (ox + sx * 2, oy + sy * 12), (ox + sx * 2, oy + sy * 28),
                             (ox + sx * 2, oy + sy * 42), (ox + sx * 2, oy + sy * 52), 3.2, 2.6, 0.8, steps=40)
        # Diagonal chamfer bar
        stamp_tapered_bezier(border_mask, (ox + sx * 12, oy + sy * 2), (ox + sx * 8, oy + sy * 6),
                             (ox + sx * 6, oy + sy * 8), (ox + sx * 2, oy + sy * 12), 3.0, 3.4, 3.0, steps=24)
        # Delicate interior corner flourish scroll
        stamp_tapered_bezier(border_mask, (ox + sx * 15, oy + sy * 15), (ox + sx * 28, oy + sy * 14),
                             (ox + sx * 36, oy + sy * 24), (ox + sx * 26, oy + sy * 28), 2.3, 1.8, 0.6, steps=32)
        stamp_tapered_bezier(border_mask, (ox + sx * 15, oy + sy * 15), (ox + sx * 14, oy + sy * 28),
                             (ox + sx * 24, oy + sy * 36), (ox + sx * 28, oy + sy * 26), 2.3, 1.8, 0.6, steps=32)
        # Small corner inlaid diamond rivet
        rx, ry = ox + sx * 16.0, oy + sy * 16.0
        diam = np.abs(xx - rx) + np.abs(yy - ry)
        np.maximum(border_mask, np.clip(5.2 - diam + 0.6, 0.0, 1.0), out=border_mask)

    metal = sculpt_metallic_relief(
        border_mask,
        base_rgb=(0.82, 0.74, 0.52),
        hi_rgb=(1.00, 0.96, 0.82),
        dark_rgb=(0.36, 0.30, 0.20),
        rim_rgb=(1.00, 0.90, 0.62),
        bevel_px=3.0,
        glow_rgb=(0.95, 0.82, 0.48),
        glow_sigma=3.5,
        glow_strength=0.18,
        outline_dark=0.55,
    )
    canvas = alpha_over(canvas, metal)
    return to_pil_rgba(canvas)


def build_map_parchment_bg(out_w=640, out_h=400):
    """Antique dark slate-parchment cartography surface inspired by Hollow Knight / Silksong maps."""
    W, H = out_w, out_h
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    rng = np.random.default_rng(1337)

    # Multi-octave organic antique parchment/slate fiber grain
    n1 = gaussian_filter(rng.normal(0.0, 1.0, (H, W)).astype(np.float32), sigma=1.0)
    n2 = gaussian_filter(rng.normal(0.0, 1.0, (H, W)).astype(np.float32), sigma=6.0)
    n3 = gaussian_filter(rng.normal(0.0, 1.0, (H, W)).astype(np.float32), sigma=24.0)
    # Subtle woven fiber streaks
    fib_h = gaussian_filter(rng.normal(0.0, 1.0, (H, W)).astype(np.float32), sigma=(0.7, 9.0))
    fib_v = gaussian_filter(rng.normal(0.0, 1.0, (H, W)).astype(np.float32), sigma=(9.0, 0.7))
    tex = n1 * 0.012 + n2 * 0.018 + n3 * 0.025 + (fib_h + fib_v) * 0.009

    # Warm candlelit center fading to rich deep sepia-indigo cartographic vignette
    nx = (xx - W * 0.5) / (W * 0.52)
    ny = (yy - H * 0.5) / (H * 0.55)
    rad2 = nx * nx + ny * ny
    vig = np.clip(1.0 - rad2 * 0.48, 0.42, 1.0)

    r = np.clip((0.088 + tex) * vig, 0.0, 1.0)
    g = np.clip((0.092 + tex * 0.95) * vig, 0.0, 1.0)
    b = np.clip((0.118 + tex * 0.85) * vig, 0.0, 1.0)

    # Faint antique latitude/longitude cartography gridlines & subtle concentric compass arcs
    grid_x = np.exp(-((xx % 64.0) / 0.8) ** 2) + np.exp(-(((64.0 - xx % 64.0)) / 0.8) ** 2)
    grid_y = np.exp(-((yy % 64.0) / 0.8) ** 2) + np.exp(-(((64.0 - yy % 64.0)) / 0.8) ** 2)
    grid = np.clip(grid_x + grid_y, 0.0, 1.0) * 0.055 * vig

    # Faint cartographic rhumb circle in background
    cd = np.sqrt((xx - W * 0.5) ** 2 + (yy - H * 0.5) ** 2)
    rhumb = (np.exp(-((cd - 152.0) / 1.0) ** 2) + np.exp(-((cd - 236.0) / 1.0) ** 2)) * 0.065 * vig

    r = np.clip(r + (grid + rhumb) * 0.92, 0.0, 1.0)
    g = np.clip(g + (grid + rhumb) * 0.82, 0.0, 1.0)
    b = np.clip(b + (grid + rhumb) * 0.58, 0.0, 1.0)

    # Inner double antique-brass hairline rule with degree ticks along outer edges
    dx_e = np.minimum(xx, W - 1 - xx)
    dy_e = np.minimum(yy, H - 1 - yy)
    d_e = np.minimum(dx_e, dy_e)
    rule1 = np.clip(1.1 - np.abs(d_e - 9.0), 0.0, 1.0) * 0.45
    rule2 = np.clip(0.9 - np.abs(d_e - 15.0), 0.0, 1.0) * 0.25
    # Fine border ruler ticks between d=9 and d=15
    tick_x = ((d_e >= 9.0) & (d_e <= 15.0) & (dy_e < 16.0) & ((xx.astype(int) % 24) == 0)).astype(np.float32) * 0.28
    tick_y = ((d_e >= 9.0) & (d_e <= 15.0) & (dx_e < 16.0) & ((yy.astype(int) % 24) == 0)).astype(np.float32) * 0.28
    orn = np.clip(rule1 + rule2 + tick_x + tick_y, 0.0, 1.0)

    r = r * (1.0 - orn) + 0.78 * orn
    g = g * (1.0 - orn) + 0.68 * orn
    b = b * (1.0 - orn) + 0.46 * orn

    rgba = np.dstack([r, g, b, np.ones((H, W), dtype=np.float32)])
    return to_pil_rgba(rgba)


def build_compass_rose(out_size=288):
    """Antique brass & ivory 8-point cartographer's compass rose with split-facet shading (NO letters!)."""
    S = out_size * 2  # 576x576
    cx = cy = S * 0.5
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    rr = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    canvas = np.zeros((S, S, 4), dtype=np.float32)

    # 1. Outer finely graduated double astrolabe rings + 32 tick marks
    ring_m = np.zeros((S, S), dtype=np.float32)
    np.maximum(ring_m, np.clip(3.2 - np.abs(rr - S * 0.34), 0.0, 1.0), out=ring_m)
    np.maximum(ring_m, np.clip(2.0 - np.abs(rr - S * 0.305), 0.0, 1.0), out=ring_m)
    np.maximum(ring_m, np.clip(1.6 - np.abs(rr - S * 0.19), 0.0, 1.0), out=ring_m)
    for k in range(32):
        a = k * (2.0 * math.pi / 32.0)
        ca, sa = math.cos(a), math.sin(a)
        r0 = S * (0.285 if k % 4 == 0 else 0.305)
        r1 = S * 0.340
        stamp_tapered_bezier(ring_m, (cx + ca * r0, cy + sa * r0), (cx + ca * (r0 + r1) * 0.5, cy + sa * (r0 + r1) * 0.5),
                             (cx + ca * r1, cy + sa * r1), (cx + ca * r1, cy + sa * r1), 1.6, 1.6, 1.6, steps=12)

    ring_sc = sculpt_metallic_relief(
        ring_m,
        base_rgb=(0.80, 0.72, 0.52),
        hi_rgb=(1.00, 0.96, 0.84),
        dark_rgb=(0.34, 0.28, 0.18),
        rim_rgb=(0.98, 0.90, 0.68),
        bevel_px=3.5,
        glow_rgb=(0.92, 0.80, 0.52),
        glow_sigma=5.0,
        glow_strength=0.16,
        outline_dark=0.50,
    )
    canvas = alpha_over(canvas, ring_sc)

    # 2. Classic split-facet light/shadow 8-pointed compass star!
    # Draw secondary intercardinal points first, then primary cardinal points on top
    def add_star_points(angles, length, half_base, col_light, col_dark):
        nonlocal canvas
        for a in angles:
            ca, sa = math.cos(-a), math.sin(-a)
            lx = dx * ca - dy * sa
            ly = dx * sa + dy * ca
            in_x = (lx >= 0.0) & (lx <= length)
            t = np.clip(lx / length, 0.0, 1.0)
            hw = half_base * (1.0 - t)
            m = np.clip(hw - np.abs(ly) + 0.9, 0.0, 1.0) * in_x
            if not np.any(m > 0.01):
                continue
            # Split along centerline ly >= 0 (bright ivory-gold) vs ly < 0 (shaded antique bronze)
            is_lit = (ly >= 0.0).astype(np.float32)
            cl = np.array(col_light, np.float32)[None, None, :]
            cd = np.array(col_dark, np.float32)[None, None, :]
            # Subtle gradient along needle toward glowing tip
            tip_boost = 0.85 + 0.22 * t[..., None]
            rgb = np.clip((cl * is_lit[..., None] + cd * (1.0 - is_lit[..., None])) * tip_boost, 0.0, 1.0)
            # Crisp dark outline
            out_a = np.clip(gaussian_filter(m, sigma=1.1) * 1.4 - m, 0.0, 1.0) * 0.55
            canvas = alpha_over(canvas, np.dstack([np.full((S, S, 3), 0.03, np.float32), out_a]))
            canvas = alpha_over(canvas, np.dstack([rgb, m]))

    add_star_points(
        [math.pi * 0.25 + i * math.pi * 0.5 for i in range(4)],
        S * 0.30, S * 0.052,
        (0.76, 0.68, 0.48), (0.34, 0.28, 0.18),
    )
    add_star_points(
        [-math.pi * 0.5 + i * math.pi * 0.5 for i in range(4)],
        S * 0.445, S * 0.068,
        (0.98, 0.94, 0.82), (0.50, 0.40, 0.24),
    )

    # 3. Sculpted central compass boss jewel
    boss_m = np.clip(S * 0.048 - rr + 1.0, 0.0, 1.0)
    boss = sculpt_metallic_relief(
        boss_m,
        base_rgb=(0.94, 0.86, 0.62),
        hi_rgb=(1.00, 1.00, 0.94),
        dark_rgb=(0.42, 0.32, 0.18),
        rim_rgb=(1.00, 0.94, 0.72),
        bevel_px=12.0,
        glow_rgb=(1.00, 0.88, 0.56),
        glow_sigma=8.0,
        glow_strength=0.32,
        outline_dark=0.55,
    )
    canvas = alpha_over(canvas, boss)
    return to_pil_rgba(canvas).resize((out_size, out_size), Image.LANCZOS)


def build_hud_vessel(out_size=256):
    """Silksong-style carved ivory & antique-gold circular Soul Vessel bezel with hollow center."""
    S = out_size * 2  # 512x512
    cx = cy = S * 0.5
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    rr = np.sqrt(dx * dx + dy * dy)

    mask = np.zeros((S, S), dtype=np.float32)
    # Main sculpted circular medallion bezel (hollow center r < 156!)
    ring = np.clip(182.0 - rr + 1.0, 0.0, 1.0) * np.clip(rr - 156.0 + 1.0, 0.0, 1.0)
    # Subtle outer concentric filigree ring
    ring2 = np.clip(4.0 - np.abs(rr - 196.0), 0.0, 1.0)
    np.maximum(mask, ring, out=mask)
    np.maximum(mask, ring2 * 0.85, out=mask)

    # Swept Silksong gothic crest wings hugging left, right, top & bottom of the vessel
    for s in (-1.0, 1.0):
        stamp_tapered_bezier(mask, (cx + s * 172, cy - 30), (cx + s * 228, cy - 88),
                             (cx + s * 238, cy - 158), (cx + s * 188, cy - 192), 11.0, 8.5, 1.2)
        stamp_tapered_bezier(mask, (cx + s * 174, cy + 20), (cx + s * 232, cy + 72),
                             (cx + s * 224, cy + 148), (cx + s * 172, cy + 186), 9.5, 7.2, 1.0)
        stamp_tapered_bezier(mask, (cx + s * 42, cy - 178), (cx + s * 102, cy - 226),
                             (cx + s * 165, cy - 210), (cx + s * 195, cy - 160), 7.5, 5.2, 0.8)
        stamp_leaf_petal(mask, (cx + s * 176, cy), (cx + s * 242, cy - 8), 11.5, curve=-0.10 * s)

    # Top & bottom diamond crown finials
    stamp_leaf_petal(mask, (cx, cy - 172), (cx, cy - 238), 15.0, curve=0.0)
    stamp_leaf_petal(mask, (cx, cy + 172), (cx, cy + 228), 12.0, curve=0.0)

    sculpted = sculpt_metallic_relief(
        mask,
        base_rgb=(0.90, 0.87, 0.79),
        hi_rgb=(1.00, 0.99, 0.95),
        dark_rgb=(0.38, 0.34, 0.28),
        rim_rgb=(0.98, 0.94, 0.82),
        bevel_px=10.0,
        glow_rgb=(0.68, 0.96, 0.94),
        glow_sigma=10.0,
        glow_strength=0.22,
        outline_dark=0.72,
    )
    # Keep interior glass cavity cleanly transparent so the live soul orb shows vividly behind!
    inner_clear = np.clip((rr - 153.0) / 4.0, 0.0, 1.0)
    sculpted[..., 3] *= inner_clear
    return to_pil_rgba(sculpted).resize((out_size, out_size), Image.LANCZOS)


def build_jade_socket_well(out_size=192):
    """Nine-Sols Taopunk subtle dark-slate 8-segment PCB octagonal socket well (recessed & understated)."""
    S = out_size * 2  # 384x384
    cx = cy = S * 0.5
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx = (xx - cx) / 1.0
    dy = (yy - cy) / 0.72  # 3D isometric foreshortening!

    oct_d = np.maximum(np.maximum(np.abs(dx), np.abs(dy)), (np.abs(dx) + np.abs(dy)) * 0.7071)
    ang = np.arctan2(dy, dx)
    # 8 subtle dark radial seam cuts matching Nine Sols' segmented motherboard aperture sockets!
    seam_phase = np.abs(((ang + math.pi / 8.0) % (math.pi / 4.0)) - math.pi / 8.0)
    seg_cut = np.clip((seam_phase - 0.045) / 0.025, 0.0, 1.0)

    canvas = np.zeros((S, S, 4), dtype=np.float32)

    # 1. Deep dark obsidian-indigo recessed PCB well interior
    well_m = np.clip(S * 0.355 - oct_d + 1.2, 0.0, 1.0)
    well_grad = np.clip(0.015 + 0.036 * ((dx + dy) / (S * 0.55) + 0.5), 0.012, 0.062)
    well_rgb = np.dstack([well_grad * 0.65, well_grad * 0.92, well_grad * 1.35])
    canvas = alpha_over(canvas, np.dstack([well_rgb, well_m * 0.94]))

    # 2. Cool muted slate-teal 8-segment outer octagonal PCB aperture ring (lets glowing translucent Jades pop!)
    ring_m = np.clip(S * 0.430 - oct_d + 1.2, 0.0, 1.0) * np.clip(oct_d - S * 0.320 + 1.2, 0.0, 1.0) * seg_cut
    outer_hair = np.clip(2.4 - np.abs(oct_d - S * 0.452), 0.0, 1.0) * 0.55
    np.maximum(ring_m, outer_hair, out=ring_m)

    rim_sc = sculpt_metallic_relief(
        ring_m,
        base_rgb=(0.24, 0.34, 0.44),
        hi_rgb=(0.56, 0.70, 0.80),
        dark_rgb=(0.07, 0.11, 0.18),
        rim_rgb=(0.44, 0.58, 0.68),
        bevel_px=6.5,
        glow_rgb=None,
        outline_dark=0.58,
    )
    canvas = alpha_over(canvas, rim_sc)
    return to_pil_rgba(canvas).resize((out_size, out_size), Image.LANCZOS)


def build_jade_vein_node(out_size=128):
    """
    Authentic Nine-Sols 8-Segment Bagua/Iris Octagonal Vein Capacity Node (算力/灵脉):
    Eight crisp sculpted antique-gold beveled arc-blocks separated by hairline radial seams
    around a recessed dark octagonal jewel chamber + fine octagonal outer wire ring!
    """
    S = out_size * 2  # 256x256
    cx = cy = S * 0.5
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    oct_d = np.maximum(np.maximum(np.abs(dx), np.abs(dy)), (np.abs(dx) + np.abs(dy)) * 0.7071)
    ang = np.arctan2(dy, dx)

    # Radial dark seams at the 8 vertices (multiples of 45 deg offset by 22.5 deg) -> 8 distinct blocks!
    vert_dist = np.abs(((ang + math.pi / 8.0) % (math.pi / 4.0)) - math.pi / 8.0)
    # Convert angular distance to approximate pixel gap width at r = 0.36*S
    gap_px = vert_dist * (S * 0.36)
    seg_mask = np.clip((gap_px - 2.6) / 1.4, 0.0, 1.0)

    canvas = np.zeros((S, S, 4), dtype=np.float32)

    # 1. Dark recessed octagonal chamber
    well_m = np.clip(S * 0.43 - oct_d + 1.0, 0.0, 1.0)
    canvas = alpha_over(canvas, np.dstack([
        np.full((S, S), 0.025, np.float32),
        np.full((S, S), 0.040, np.float32),
        np.full((S, S), 0.072, np.float32),
        well_m * 0.96,
    ]))

    # 2. Eight crisp sculpted champagne-gold iris segments + razor outer octagonal rim
    seg_ring = np.clip(S * 0.425 - oct_d + 1.0, 0.0, 1.0) * np.clip(oct_d - S * 0.285 + 1.0, 0.0, 1.0) * seg_mask
    outer_rim = np.clip(2.6 - np.abs(oct_d - S * 0.455), 0.0, 1.0) * 0.92
    inner_rim = np.clip(1.8 - np.abs(oct_d - S * 0.258), 0.0, 1.0) * 0.62
    bezel_m = np.maximum(seg_ring, np.maximum(outer_rim, inner_rim))

    rim_sc = sculpt_metallic_relief(
        bezel_m,
        base_rgb=(0.82, 0.76, 0.56),
        hi_rgb=(1.00, 0.98, 0.86),
        dark_rgb=(0.30, 0.26, 0.18),
        rim_rgb=(1.00, 0.94, 0.72),
        bevel_px=5.5,
        glow_rgb=(0.98, 0.88, 0.56),
        glow_sigma=4.0,
        glow_strength=0.14,
        outline_dark=0.72,
    )
    canvas = alpha_over(canvas, rim_sc)
    return to_pil_rgba(canvas).resize((out_size, out_size), Image.LANCZOS)


def build_hud_hp_gem(filled=True, out_size=96):
    """Sculpted Silksong/Ori crystal dewdrop-shield HP jewel set in an ivory-gold bezel."""
    S = out_size * 2  # 192x192
    cx, cy = S * 0.5, S * 0.52
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    dx = (xx - cx) / (S * 0.30)
    dy = (yy - cy) / (S * 0.34)
    # Teardrop/shield crystal silhouette: tapered at top, rounded plump jewel at bottom
    width_mod = np.where(dy < 0.0, 1.0 + 0.42 * dy, 1.0 - 0.18 * dy)
    width_mod = np.maximum(width_mod, 0.12)
    shape_d = np.sqrt((dx / width_mod) ** 2 + dy ** 2)

    canvas = np.zeros((S, S, 4), dtype=np.float32)
    bezel_m = np.clip((1.14 - shape_d) * 24.0, 0.0, 1.0) * np.clip((shape_d - 0.82) * 24.0, 0.0, 1.0)
    gem_m = np.clip((0.88 - shape_d) * 24.0, 0.0, 1.0)

    if filled:
        gem_sc = sculpt_metallic_relief(
            gem_m,
            base_rgb=(0.26, 0.96, 0.82),
            hi_rgb=(0.96, 1.00, 0.99),
            dark_rgb=(0.06, 0.42, 0.44),
            rim_rgb=(0.68, 1.00, 0.94),
            bevel_px=26.0,
            glow_rgb=(0.30, 0.98, 0.86),
            glow_sigma=14.0,
            glow_strength=0.58,
            outline_dark=0.0,
        )
        # Crisp bright specular catchlight dot upper-left
        spec_d = np.sqrt(((xx - (cx - S * 0.09)) ** 2) + ((yy - (cy - S * 0.08)) ** 2))
        spec_dot = np.clip(1.0 - spec_d / (S * 0.075), 0.0, 1.0) ** 2.0
        gem_sc = alpha_over(gem_sc, np.dstack([
            np.ones((S, S), np.float32), np.ones((S, S), np.float32), np.ones((S, S), np.float32), spec_dot * 0.85
        ]))
        canvas = alpha_over(canvas, gem_sc)
        bezel_sc = sculpt_metallic_relief(
            bezel_m,
            base_rgb=(0.92, 0.88, 0.76),
            hi_rgb=(1.00, 0.99, 0.95),
            dark_rgb=(0.44, 0.38, 0.28),
            rim_rgb=(1.00, 0.96, 0.82),
            bevel_px=6.5,
            glow_rgb=None,
            outline_dark=0.68,
        )
        canvas = alpha_over(canvas, bezel_sc)
    else:
        # Hollow dark carved empty bezel
        canvas = alpha_over(canvas, np.dstack([
            np.full((S, S), 0.04, np.float32),
            np.full((S, S), 0.07, np.float32),
            np.full((S, S), 0.12, np.float32),
            gem_m * 0.86,
        ]))
        bezel_sc = sculpt_metallic_relief(
            bezel_m,
            base_rgb=(0.42, 0.44, 0.48),
            hi_rgb=(0.68, 0.70, 0.74),
            dark_rgb=(0.16, 0.18, 0.22),
            rim_rgb=(0.56, 0.60, 0.66),
            bevel_px=6.0,
            glow_rgb=None,
            outline_dark=0.65,
        )
        canvas = alpha_over(canvas, bezel_sc)

    return to_pil_rgba(canvas).resize((out_size, out_size), Image.LANCZOS)


# =========================================================================
# PACKING & C++ HEADER GENERATION
# =========================================================================

def main():
    print("Building high-craft UI Chrome Atlas (2048x1408 RGBA)...")

    # 1. Extract painted centerpieces & inlay sacred cabochon gems so Crests stand pure without empty socket holes
    crest_silk = extract_painted_emblem(
        os.path.join(SRC_DIR, "crest_silk.jpg"), 480,
        socket_keeps=[(0.50, 0.28, 0.075), (0.33, 0.62, 0.075), (0.67, 0.62, 0.075)],
        cutout_thresh=14, ext_thresh=20,
    )
    crest_silk = inlay_crest_gems(crest_silk, [
        (0.500, 0.229, 0.036, (0.98, 0.32, 0.34), (0.76, 0.14, 0.18), (0.24, 0.04, 0.06), (1.00, 0.86, 0.82)),
        (0.292, 0.644, 0.035, (0.98, 0.32, 0.34), (0.76, 0.14, 0.18), (0.24, 0.04, 0.06), (1.00, 0.86, 0.82)),
        (0.708, 0.644, 0.035, (0.98, 0.32, 0.34), (0.76, 0.14, 0.18), (0.24, 0.04, 0.06), (1.00, 0.86, 0.82)),
    ])
    crest_aegis = extract_painted_emblem(
        os.path.join(SRC_DIR, "crest_aegis.jpg"), 480,
        socket_keeps=[(0.50, 0.36, 0.085), (0.38, 0.57, 0.085), (0.62, 0.57, 0.085)],
        cutout_thresh=0, ext_thresh=20,
    )
    crest_aegis = inlay_crest_gems(crest_aegis, [
        (0.500, 0.358, 0.042, (1.00, 0.84, 0.36), (0.86, 0.58, 0.16), (0.30, 0.18, 0.05), (1.00, 0.96, 0.78)),
        (0.373, 0.576, 0.041, (1.00, 0.84, 0.36), (0.86, 0.58, 0.16), (0.30, 0.18, 0.05), (1.00, 0.96, 0.78)),
        (0.627, 0.576, 0.041, (1.00, 0.84, 0.36), (0.86, 0.58, 0.16), (0.30, 0.18, 0.05), (1.00, 0.96, 0.78)),
        (0.500, 0.500, 0.025, (1.00, 0.92, 0.54), (0.92, 0.68, 0.22), (0.34, 0.22, 0.08), (1.00, 0.99, 0.88)),
    ])
    astrolabe_wheel = extract_luminous_ring(
        os.path.join(SRC_DIR, "astrolabe_ring.jpg"), 640,
    )

    # 2. Generate 4x/2x supersampled sculpted UI ornaments & 9-slice plates
    crest_astral     = build_crest_astral(astrolabe_wheel, 480)
    panel_9slice     = build_panel_frame_9slice(384)
    map_parchment    = build_map_parchment_bg(640, 400)
    corner_filigree  = build_corner_filigree(256)
    header_divider   = build_header_divider(640, 96)
    compass_rose     = build_compass_rose(288)
    hud_vessel       = build_hud_vessel(256)
    jade_socket      = build_jade_socket_well(192)
    jade_vein        = build_jade_vein_node(128)
    hud_hp_full      = build_hud_hp_gem(True, 96)
    hud_hp_empty     = build_hud_hp_gem(False, 96)

    # 3. Deterministic atlas placement with >=16px mipmap-safe gutters
    items = [
        ("CrestSilk",        crest_silk,      680,   16),
        ("CrestAegis",       crest_aegis,    1184,   16),
        ("CrestAstral",      crest_astral,     16,  680),
        ("AstrolabeWheel",   astrolabe_wheel,  16,   16),
        ("PanelFrame9Slice", panel_9slice,   1184,  680),
        ("MapParchmentBg",   map_parchment,   520,  680),
        ("CornerFiligree",   corner_filigree,1688,   16),
        ("HeaderDivider",    header_divider,   16, 1184),
        ("CompassRose",      compass_rose,   1592,  680),
        ("HudVessel",        hud_vessel,     1688,  296),
        ("JadeSocketWell",   jade_socket,     680, 1184),
        ("JadeVeinNode",     jade_vein,       896, 1184),
        ("HudHpFull",        hud_hp_full,    1048, 1184),
        ("HudHpEmpty",       hud_hp_empty,   1168, 1184),
    ]

    atlas = Image.new("RGBA", (ATLAS_W, ATLAS_H), (0, 0, 0, 0))
    rects = []
    for name, img, x, y in items:
        w, h = img.size
        assert x + w <= ATLAS_W - 8 and y + h <= ATLAS_H - 8, f"{name} out of bounds!"
        atlas.paste(img, (x, y))
        u0 = (x + 0.5) / ATLAS_W
        v0 = (y + 0.5) / ATLAS_H
        u1 = (x + w - 0.5) / ATLAS_W
        v1 = (y + h - 0.5) / ATLAS_H
        rects.append((name, u0, v0, u1, v1, w / float(h), w, h))

    os.makedirs(os.path.dirname(OUT_ATLAS), exist_ok=True)
    atlas.save(OUT_ATLAS, "PNG", optimize=True)
    kb = os.path.getsize(OUT_ATLAS) / 1024.0
    print(f"Saved {OUT_ATLAS} ({ATLAS_W}x{ATLAS_H}, {kb:.1f} KB)")

    # 4. Write C++ header ui_chrome_data.h
    lines = [
        "#pragma once",
        "// Auto-generated by tools/build_ui_chrome_atlas.py — DO NOT EDIT MANUALLY",
        "",
        "namespace gd {",
        "",
        "enum class UiChromeId : int {",
    ]
    for idx, (name, *_rest) in enumerate(rects):
        lines.append(f"    {name} = {idx},")
    lines += [
        "    Count",
        "};",
        "",
        "struct UiChromeRect {",
        "    float u0, v0, u1, v1;",
        "    float aspect; // width / height",
        "    float texW, texH;",
        "};",
        "",
        "inline const UiChromeRect& getUiChromeRect(UiChromeId id) {",
        "    static constexpr UiChromeRect kRects[static_cast<int>(UiChromeId::Count)] = {",
    ]
    for name, u0, v0, u1, v1, asp, tw, th in rects:
        lines.append(f"        {{{u0:.6f}f, {v0:.6f}f, {u1:.6f}f, {v1:.6f}f, {asp:.5f}f, {tw:.1f}f, {th:.1f}f}}, // {name}")
    lines += [
        "    };",
        "    int i = static_cast<int>(id);",
        "    if (i < 0 || i >= static_cast<int>(UiChromeId::Count)) i = 0;",
        "    return kRects[i];",
        "}",
        "",
        "} // namespace gd",
        "",
    ]
    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"Wrote {OUT_HEADER}")


if __name__ == "__main__":
    main()
