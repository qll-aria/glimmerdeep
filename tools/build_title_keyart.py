"""
Builds the Glimmerdeep Title Screen key art and carved sandstone Logo textures
from the curated artwork in tools/ui_sources/:
  - app/src/main/assets/textures/title_keyart.png (1600x900 RGB — crisp 16:9 for RP6 1080p)
  - app/src/main/assets/textures/title_logo.png   (1024x420 RGBA — surgical matte cutout + warm shadow)

Usage:
  python tools/build_title_keyart.py
"""

from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = ROOT / "tools" / "ui_sources"
OUT_DIR = ROOT / "app" / "src" / "main" / "assets" / "textures"

KEYART_W, KEYART_H = 1600, 900
LOGO_W, LOGO_H = 1024, 420


def build_keyart() -> Image.Image:
    src_path = SRC_DIR / "title_keyart_src.jpg"
    img = Image.open(src_path).convert("RGB")
    # Center-crop to exact 16:9 before high-quality Lanczos resize (zero distortion)
    w, h = img.size
    target_aspect = KEYART_W / KEYART_H
    cur_aspect = w / h
    if cur_aspect > target_aspect:
        new_w = int(round(h * target_aspect))
        left = (w - new_w) // 2
        img = img.crop((left, 0, left + new_w, h))
    elif cur_aspect < target_aspect:
        new_h = int(round(w / target_aspect))
        top = (h - new_h) // 2
        img = img.crop((0, top, w, top + new_h))

    img = img.resize((KEYART_W, KEYART_H), Image.Resampling.LANCZOS)

    # Subtle bottom-left darkening feather so the minimalist left menu reads with effortless contrast
    # without ever touching Yimu, the crimson banner, or the sunset citadel!
    arr = np.asarray(img, dtype=np.float32) / 255.0
    yy, xx = np.mgrid[0:KEYART_H, 0:KEYART_W].astype(np.float32)
    xn = xx / KEYART_W
    yn = yy / KEYART_H
    # Gentle cinema edge vignette + calm dark pocket on lower-left menu zone (x < 0.24, y > 0.56)
    menu_pocket = np.clip((0.28 - xn) / 0.28, 0.0, 1.0) ** 1.7 * np.clip((yn - 0.50) / 0.35, 0.0, 1.0) ** 1.3
    arr *= (1.0 - 0.22 * menu_pocket[:, :, None])
    out = Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), "RGB")
    out_path = OUT_DIR / "title_keyart.png"
    out.save(out_path, optimize=True)
    print(f"[OK] Wrote {out_path} ({out_path.stat().st_size / 1024:.1f} KB)")
    return out


def build_logo() -> Image.Image:
    src_path = SRC_DIR / "title_logo_src.jpg"
    raw = Image.open(src_path).convert("RGB")
    arr = np.asarray(raw, dtype=np.float32)

    # Tight content crop around the sculpted '萤渊 / GLIMMERDEEP' lettering
    mx = arr.max(axis=2)
    ys, xs = np.where(mx > 24)
    pad = 24
    x0 = max(0, int(xs.min()) - pad)
    y0 = max(0, int(ys.min()) - pad)
    x1 = min(arr.shape[1], int(xs.max()) + pad + 1)
    y1 = min(arr.shape[0], int(ys.max()) + pad + 1)
    crop = arr[y0:y1, x0:x1]

    # Surgical alpha matte from pure-black background:
    # - Pixels with maxRGB <= 14 are pure JPEG background -> alpha = 0
    # - Pixels with maxRGB >= 44 are solid carved sandstone/bevel -> alpha = 1
    # - Smoothstep in between preserves crisp anti-aliased stone bevel edges with zero black halo
    cmx = crop.max(axis=2)
    t = np.clip((cmx - 14.0) / (44.0 - 14.0), 0.0, 1.0)
    alpha = t * t * (3.0 - 2.0 * t)

    # Un-premultiply partial edge pixels gently against black so dark bevel edges stay warm umber
    safe_a = np.maximum(alpha, 0.35)
    rgb_clean = np.where((alpha > 0.01)[:, :, None] & (alpha < 0.99)[:, :, None],
                         np.clip(crop / safe_a[:, :, None], 0.0, 255.0),
                         crop)

    fg_rgba = np.zeros((crop.shape[0], crop.shape[1], 4), dtype=np.uint8)
    fg_rgba[:, :, :3] = np.clip(rgb_clean + 0.5, 0, 255).astype(np.uint8)
    fg_rgba[:, :, 3] = np.clip(alpha * 255.0 + 0.5, 0, 255).astype(np.uint8)
    fg_img = Image.fromarray(fg_rgba, "RGBA")

    # Fit centered into LOGO_W x LOGO_H with breathing margin for warm drop shadow & glow
    margin_x, margin_y = 26, 26
    avail_w = LOGO_W - margin_x * 2
    avail_h = LOGO_H - margin_y * 2
    scale = min(avail_w / fg_img.width, avail_h / fg_img.height)
    nw = int(round(fg_img.width * scale))
    nh = int(round(fg_img.height * scale))
    fg_resized = fg_img.resize((nw, nh), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", (LOGO_W, LOGO_H), (0, 0, 0, 0))
    px = (LOGO_W - nw) // 2
    py = (LOGO_H - nh) // 2

    # Soft deep plum-umber shadow + subtle crisp carved rim lift so letters pop off sunset dusk sky
    alpha_ch = fg_resized.getchannel("A")
    shadow_a = alpha_ch.filter(ImageFilter.GaussianBlur(radius=9.5))
    shadow_arr = np.asarray(shadow_a, dtype=np.float32) * 0.62
    shadow_img = Image.new("RGBA", (nw, nh), (22, 8, 12, 0))
    shadow_img.putalpha(Image.fromarray(np.clip(shadow_arr, 0, 255).astype(np.uint8)))

    tight_a = alpha_ch.filter(ImageFilter.GaussianBlur(radius=2.2))
    tight_arr = np.asarray(tight_a, dtype=np.float32) * 0.72
    tight_img = Image.new("RGBA", (nw, nh), (18, 6, 10, 0))
    tight_img.putalpha(Image.fromarray(np.clip(tight_arr, 0, 255).astype(np.uint8)))

    canvas.alpha_composite(shadow_img, (px, py + 7))
    canvas.alpha_composite(tight_img, (px, py + 2))
    canvas.alpha_composite(fg_resized, (px, py))

    out_path = OUT_DIR / "title_logo.png"
    canvas.save(out_path, optimize=True)
    print(f"[OK] Wrote {out_path} ({out_path.stat().st_size / 1024:.1f} KB, aspect={LOGO_W/LOGO_H:.3f})")
    return canvas


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    build_keyart()
    build_logo()


if __name__ == "__main__":
    main()
