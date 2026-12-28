"""
Build the definitive handcrafted 亦木 (Yimu) protagonist & VFX atlases from 亦木皮肤-RP6.zip:
  1. app/src/main/assets/textures/yimu_hero_atlas.png  (2048x2048 RGBA, 81 frames across 28 clips)
  2. app/src/main/assets/textures/yimu_vfx_atlas.png   (1024x1024 RGBA, 16 VFX sprites incl. Clawline silk/needle set)
  3. app/src/main/cpp/yimu_anim_data.h                 (exact C++ clip table, frame UVs, per-frame body/foot anchors)
  4. build/yimu_qa/yimu_24clips_qa_p1.png & p2.png & yimu_vfx_qa.png (visual QA sheets; override with YIMU_QA_DIR)
"""
import json
import os
import zipfile
from collections import deque
import numpy as np
from PIL import Image, ImageDraw

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(SCRIPT_DIR)
# Raw ~132MB Yimu skin zip is NOT committed to Git (GitHub 100MB per-file limit).
# Override with env YIMU_MOD_ZIP on other machines; default preserves original local path on this PC.
MOD_ZIP = os.environ.get("YIMU_MOD_ZIP", r"D:\BaiduNetdiskDownload\RP6-皮肤转换\亦木皮肤-RP6.zip")
# Vendored frame catalog (was in a Gemini session scratch folder that could be wiped).
CATALOG_JSON = os.environ.get("YIMU_CATALOG_JSON", os.path.join(SCRIPT_DIR, "yimu_catalog.json"))
OUT_HERO_ATLAS = os.path.join(ROOT, "app", "src", "main", "assets", "textures", "yimu_hero_atlas.png")
OUT_VFX_ATLAS = os.path.join(ROOT, "app", "src", "main", "assets", "textures", "yimu_vfx_atlas.png")
OUT_HEADER = os.path.join(ROOT, "app", "src", "main", "cpp", "yimu_anim_data.h")
# QA sheets go into gitignored build/ folder instead of an external agent scratch directory.
QA_DIR = os.environ.get("YIMU_QA_DIR", os.path.join(ROOT, "build", "yimu_qa"))

# 26 handcrafted animation clips matched 1:1 to real Silksong 亦木 mod footage (ref_silksong_yimu.mp4)!
# STRICT RULE #1: EVERY SINGLE OUTPUT FRAME IS VERIFIED UPRIGHT & NATIVELY FACING LEFT (<-)!
# STRICT RULE #2: heightRatio uses ORIGINAL UNRESIZED pixel height / Idle height -> 100% CONSTANT HEAD SIZE!
CLIPS = [
    # 1:1 Real Silksong sleek tall-horned Idle: single held frame 1_019 (cloak breeze is done via hem vertex sway in C++)
    ("Idle",       1.0,  True,  0, [("1_019", 0, False)]),
    # 1:1 Real Silksong rear-3/4 sleek Turn into Idle (strictly LEFT)
    ("Turn",      16.0,  False, 0, [("1_117", 0, False), ("1_118", 0, False)]),
    # Smooth upright->stride RunStart transition (strictly LEFT)
    ("RunStart",  16.0,  False, 0, [("0_020", 0, False), ("2_128", 0, False)]),
    # Coherent 90%-tall upright RunLoop (ALL 6 from exact same 208x192 cycle, strictly LEFT — zero flat crouch!)
    ("RunLoop",   13.0,  True,  0, [("2_158", 0, False), ("2_180", 0, False), ("2_189", 0, False),
                                    ("2_207", 0, False), ("2_208", 0, False), ("2_209", 0, False)]),
    # Smooth upright RunStop brake back into Idle (strictly LEFT)
    ("RunStop",   15.0,  False, 0, [("2_252", 0, False), ("0_020", 0, False)]),
    # 1:1 Real Silksong JumpRise (ref 00:48.0..00:48.2, 00:58.0..00:58.2 — strictly LEFT!)
    ("JumpRise",  14.0,  False, 0, [("3_093", 0, False), ("3_202", 0, False), ("3_103", 0, False)]),
    # 1:1 Real Silksong JumpApex crest (ref 00:48.4, 00:51.6 — strictly LEFT!)
    ("JumpApex",  10.0,  False, 0, [("3_076", 0, False), ("3_165", 0, False)]),
    # 1:1 Real Silksong Faydown Cloak DoubleJump (ref 00:49.4 — flame wings bursting UPWARD, 1:1 head size!)
    ("DoubleJump",14.0,  False, 0, [("0_160", 0, False), ("0_114", 0, False), ("1_392", 0, False)]),
    # 1:1 Real Silksong FallLoop (ref 00:50.2..00:50.6, 00:52.6..00:53.0 — billowing crimson cloak, 1:1 head size!)
    ("FallLoop",  10.0,  True,  0, [("3_042", 0, False), ("3_043", 0, False), ("3_074", 0, False)]),
    # 1:1 Real Silksong Land knee-bend recovery (low cushion -> kneel -> rise upright into Idle!)
    ("Land",      16.0,  False, 0, [("3_370", 0, False), ("3_368", 0, False), ("3_369", 0, False)]),
    # Crisp vertical WallSlide (eyes looking LEFT away from right wall!)
    ("WallSlide",  6.0,  True,  0, [("0_059", 0, False), ("0_075", 0, False), ("0_078", 0, False)]),
    # Crisp WallJump push-off (strictly LEFT!)
    ("WallJump",  14.0,  False, 0, [("3_185", 0, False), ("3_284", 0, False)]),
    # Clean body-only Side Slash #1 (NO duplicate baked smear — pairs cleanly with Knight Slash Cln arc!)
    ("SlashSide1",22.0,  False, 0, [("1_335", 0, False), ("1_339", 0, False), ("1_354", 0, False)]),
    # Clean body-only Side Slash #2 (alternating lunging swing, eyes verified LEFT!)
    ("SlashSide2",22.0,  False, 0, [("1_376", 0, False), ("1_340", 0, False), ("1_356", 0, True)]),
    # Clean Up Slash (ALL 3 strictly LEFT!)
    ("SlashUp",   22.0,  False, 0, [("0_100", 0, False), ("0_116", 0, True),  ("0_103", 0, False)]),
    # 1:1 Real Silksong Down-Plunge Slash (all 3 strictly LEFT!)
    ("SlashDown", 22.0,  False, 0, [("0_159", 0, True),  ("0_010", 0, True),  ("0_011", 0, True)]),
    # 1:1 Real Silksong Swift-Step Blazing Dash (ref 00:47.8, 00:54.8, 00:57.2 — ALL strictly LEFT!)
    ("Dash",      22.0,  False, 0, [("2_411", 0, True),  ("2_413", 0, True),  ("2_415", 0, True), ("2_098", 0, True)]),
    # 1:1 Real Silksong Clawline / Harpoon Horizontal Bullet Zip (ref 00:46.8, 00:48.8, 00:53.8 — strictly LEFT!)
    ("Harpoon",   18.0,  False, 0, [("0_101", 0, False), ("0_125", 0, False), ("0_137", 0, False)]),
    # Fierce Needle-First Aerial Slam Dive (all 3 strictly LEFT!)
    ("SlamDive",  14.0,  True,  0, [("0_090", 0, True),  ("0_123", 0, True),  ("0_134", 0, True)]),
    # Floating Taoist Talisman + Rotating Golden Magic Circle Heal (loop frames 2..4!)
    ("Heal",       8.0,  True,  2, [("2_089", 0, False), ("2_199", 0, False), ("2_090", 0, False),
                                    ("2_091", 0, False), ("2_202", 0, False)]),
    # Coherent Runed Magic Shield Parry (strictly LEFT!)
    ("Parry",     12.0,  False, 0, [("1_023", 0, False), ("1_345", 0, False), ("3_094", 0, False)]),
    # Coherent Crimson-Gold Spirit Channeling CastSkill (strictly LEFT!)
    ("CastSkill", 13.0,  False, 0, [("2_259", 0, False), ("2_341", 0, False), ("2_380", 0, False)]),
    # Coherent Recoil Hurt (BOTH strictly LEFT!)
    ("Hurt",      14.0,  False, 0, [("0_035", 0, True),  ("1_016", 90, True)]),
    # Serene Shrine Meditation Rest (both strictly LEFT!)
    ("ShrineRest", 3.5,  True,  0, [("2_133", 0, False), ("2_134", 0, False)]),
    # Upright gentle Walk cycle (appended at end so all original clip IDs stay unchanged; strictly LEFT, no sparkles)
    ("Walk",       8.8,  True,  0, [("3_293", 0, False), ("3_175", 0, False), ("3_035", 0, False),
                                    ("3_157", 0, False), ("3_290", 0, False)]),
    # Swift Step hold-R2 sustained low Sprint cycle (recovered 1:1 from hold-R2 footage, NCC ~0.97; strictly LEFT)
    ("Sprint",    11.0,  True,  0, [("3_330", 0, False), ("1_163", 0, False), ("1_165", 0, False),
                                    ("3_329", 0, False)]),
]

# Clawline (丝线飞针) extra sprites from explicit atlas regions (appended after CLIPS so clip/VFX enum IDs 0..25 stay fixed)
# (clipName, fps, loop, loopStart, [(box in Knight/atlas0, keep_spark_r, pad)])
HARPOON_HERO_REGIONS = [
    ("HarpoonThrow", 16.0, False, 0, [((1920, 200, 2175, 455), 8, 3)]),
    ("HarpoonZip",   14.0, True,  0, [((895, 0, 1110, 195), 8, 3), ((1105, 0, 1320, 195), 8, 3)]),
]
HARPOON_VFX_KEEP_NATIVE = {"ThrownNeedle", "ThrownNeedleMotion", "GoldSilkCore", "GoldSilkSparkleA", "GoldSilkSparkleB"}

ANCHOR_X_OVERRIDES = {
# Ground-locomotion horizontal pivot overrides (verified on-device body-center alignment;
# keyed by unique frame name so shelf-pack order never affects them).
    "Idle_0": 0.4772,
    "Turn_0": 0.3190,
    "Turn_1": 0.2847,
    "RunStart_0": 0.4996,
    "RunStart_1": 0.4895,
    "RunLoop_0": 0.4796,
    "RunLoop_1": 0.5550,
    "RunLoop_2": 0.5078,
    "RunLoop_3": 0.5556,
    "RunLoop_4": 0.5080,
    "RunLoop_5": 0.5521,
    "RunStop_0": 0.4929,
    "RunStop_1": 0.5050,
    "Walk_0": 0.5739,
    "Walk_1": 0.5212,
    "Walk_2": 0.5263,
    "Walk_3": 0.5535,
    "Walk_4": 0.5445,
    "Sprint_0": 0.4564,
    "Sprint_1": 0.6511,
    "Sprint_2": 0.5245,
    "Sprint_3": 0.6557,
}


def cc_label(mask: np.ndarray):
    try:
        from scipy.ndimage import label as nd_label
        return nd_label(mask)
    except ImportError:
        h, w = mask.shape
        labels = np.zeros((h, w), dtype=np.int32)
        cid = 0
        for y in range(h):
            for x in range(w):
                if mask[y, x] and labels[y, x] == 0:
                    cid += 1
                    q = deque([(y, x)])
                    labels[y, x] = cid
                    while q:
                        cy, cx = q.popleft()
                        for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                            if 0 <= ny < h and 0 <= nx < w and mask[ny, nx] and labels[ny, nx] == 0:
                                labels[ny, nx] = cid; q.append((ny, nx))
        return labels, cid


def clean_sprite_from_box(atlas: Image.Image, box, rot_deg: int = 0, flip_h: bool = False,
                          keep_spark_r: int = 44) -> Image.Image:
    x0, y0, x1, y1 = box
    crop = atlas.crop((x0, y0, x1, y1))
    arr = np.asarray(crop)
    h, w, _ = arr.shape
    fg = arr[:, :, 3] >= 14
    labels, n = cc_label(fg)
    if n > 1:
        cx_m, cy_m = w * 0.5, h * 0.5
        best_cid, best_sc = 0, -1.0
        stats = {}
        for cid in range(1, n + 1):
            ys, xs = np.where(labels == cid)
            area = len(xs)
            mx, my = float(xs.mean()), float(ys.mean())
            tb = (xs.min() <= 1) or (xs.max() >= w - 2) or (ys.min() <= 1) or (ys.max() >= h - 2)
            dist = np.hypot((mx - cx_m) / max(1.0, w), (my - cy_m) / max(1.0, h))
            sc = area / (0.22 + dist * 2.2)
            if tb and area < 900:
                sc *= 0.12
            stats[cid] = (area, mx, my, tb, ys, xs)
            if sc > best_sc:
                best_sc = sc
                best_cid = cid
        if best_cid > 0:
            keep = (labels == best_cid)
            mys, mxs = stats[best_cid][4], stats[best_cid][5]
            stride = max(1, len(mxs) // 400)
            mpts = np.stack([mys[::stride], mxs[::stride]], axis=1).astype(np.float32)
            for cid, (area, mx, my, tb, ys, xs) in stats.items():
                if cid == best_cid:
                    continue
                d_min = float(np.sqrt(np.min((mpts[:, 0] - my) ** 2 + (mpts[:, 1] - mx) ** 2)))
                if tb:
                    if area >= 450 and d_min <= keep_spark_r * 0.65:
                        keep |= (labels == cid)
                else:
                    if d_min <= keep_spark_r:
                        keep |= (labels == cid)
            keep_soft = keep.copy()
            for _ in range(3):
                dil = keep_soft.copy()
                dil[1:, :] |= keep_soft[:-1, :]
                dil[:-1, :] |= keep_soft[1:, :]
                dil[:, 1:] |= keep_soft[:, :-1]
                dil[:, :-1] |= keep_soft[:, 1:]
                keep_soft = dil
            out = arr.copy()
            out[~keep_soft] = 0
            crop = Image.fromarray(out, mode="RGBA")

    if rot_deg == 90:
        crop = crop.transpose(Image.ROTATE_90)
    elif rot_deg == -90 or rot_deg == 270:
        crop = crop.transpose(Image.ROTATE_270)
    elif rot_deg == 180:
        crop = crop.transpose(Image.ROTATE_180)
    if flip_h:
        crop = crop.transpose(Image.FLIP_LEFT_RIGHT)

    # Tight crop with 3px margin
    arr2 = np.asarray(crop)
    ys, xs = np.where(arr2[:, :, 3] >= 10)
    if len(xs) > 0:
        crop = crop.crop((max(0, int(xs.min()) - 3), max(0, int(ys.min()) - 3),
                          min(crop.width, int(xs.max()) + 4), min(crop.height, int(ys.max()) + 4)))
    return crop


def measure_character_anchors(img: Image.Image):
    """
    Head-locked Anchor X (from 亦木's bright white horned mask/ears, ignoring swords, ribbons & flame trails!)
    and solid Foot Y (from opaque bottom legs/hem, ignoring soft glow). Eliminates horizontal frame jitter!
    """
    arr = np.asarray(img)
    h, w, _ = arr.shape
    opaque = arr[:, :, 3] >= 220
    # 1. Head-locked X: pure bright white mask pixels in upper 68% of frame!
    white_head = opaque & (arr[:, :, 0] > 224) & (arr[:, :, 1] > 214) & (arr[:, :, 2] > 208)
    white_head[int(h * 0.72):, :] = False
    hy, hx = np.where(white_head)
    if len(hx) >= 120:
        ax = float(np.median(hx)) / float(w)
    else:
        ys_o, xs_o = np.where(opaque)
        ax = (float(np.median(xs_o)) / float(w)) if len(xs_o) > 0 else 0.5

    # 2. Foot Y: bottom-most solid opaque legs/cloak pixels (ignore faint sparkle/glow at very bottom)
    solid_body = opaque & (
        ((arr[:, :, 0] < 75) & (arr[:, :, 1] < 65) & (arr[:, :, 2] < 70)) |      # dark outlines / feet
        ((arr[:, :, 0] > 110) & (arr[:, :, 1] < 95) & (arr[:, :, 2] < 95))       # crimson dress hem
    )
    by, bx = np.where(solid_body)
    if len(by) < 60:
        by, bx = np.where(opaque)
    fy = (float(np.percentile(by, 99.2)) / float(h)) if len(by) > 0 else 0.94
    return ax, fy


def clean_region_exact(atlas: Image.Image, box, keep_spark_r: int = 8, pad: int = 3,
                       min_keep_area: int = 8, flip_h: bool = False) -> Image.Image:
    """Keep primary connected component (+ nearby non-border fragments within keep_spark_r) and tight-crop.
    Used for explicit Clawline regions to preserve exact sprite pixels, anchors & height ratios."""
    crop = atlas.crop(box)
    arr = np.asarray(crop)
    h, w, _ = arr.shape
    labels, n = cc_label(arr[:, :, 3] >= 14)
    if n > 1:
        cx_m, cy_m = w * 0.5, h * 0.5
        stats = {}
        best_cid, best_sc = 0, -1.0
        for cid in range(1, n + 1):
            ys, xs = np.where(labels == cid)
            area = len(xs)
            mx, my = float(xs.mean()), float(ys.mean())
            tb = (xs.min() <= 1) or (xs.max() >= w - 2) or (ys.min() <= 1) or (ys.max() >= h - 2)
            dist = np.hypot((mx - cx_m) / max(1.0, w), (my - cy_m) / max(1.0, h))
            sc = area / (0.22 + dist * 2.2)
            if tb and area < 600:
                sc *= 0.08
            stats[cid] = (area, mx, my, tb, ys, xs)
            if sc > best_sc:
                best_sc, best_cid = sc, cid
        keep = (labels == best_cid)
        mys, mxs = stats[best_cid][4], stats[best_cid][5]
        stride = max(1, len(mxs) // 400)
        mpts = np.stack([mys[::stride], mxs[::stride]], axis=1).astype(np.float32)
        for cid, (area, mx, my, tb, ys, xs) in stats.items():
            if cid == best_cid or area < min_keep_area or tb:
                continue
            d_min = float(np.sqrt(np.min((mpts[:, 0] - my) ** 2 + (mpts[:, 1] - mx) ** 2)))
            if d_min <= keep_spark_r:
                keep |= (labels == cid)
        keep_soft = keep.copy()
        for _ in range(3):
            dil = keep_soft.copy()
            dil[1:, :] |= keep_soft[:-1, :]
            dil[:-1, :] |= keep_soft[1:, :]
            dil[:, 1:] |= keep_soft[:, :-1]
            dil[:, :-1] |= keep_soft[:, 1:]
            keep_soft = dil
        out = arr.copy()
        out[~keep_soft] = 0
        crop = Image.fromarray(out, mode="RGBA")
    if flip_h:
        crop = crop.transpose(Image.FLIP_LEFT_RIGHT)
    arr2 = np.asarray(crop)
    ys, xs = np.where(arr2[:, :, 3] >= 10)
    if len(xs) > 0:
        crop = crop.crop((max(0, int(xs.min()) - pad), max(0, int(ys.min()) - pad),
                          min(crop.width, int(xs.max()) + pad + 1), min(crop.height, int(ys.max()) + pad + 1)))
    return crop


def tight_crop_vfx(im: Image.Image, pad: int = 4) -> Image.Image:
    arr = np.asarray(im)
    ys, xs = np.where(arr[:, :, 3] >= 12)
    if len(xs) == 0:
        return im
    return im.crop((max(0, int(xs.min()) - pad), max(0, int(ys.min()) - pad),
                    min(im.width, int(xs.max()) + pad + 1), min(im.height, int(ys.max()) + pad + 1)))


def main():
    os.makedirs(QA_DIR, exist_ok=True)
    with open(CATALOG_JSON, "r") as f:
        catalog = json.load(f)

    with zipfile.ZipFile(MOD_ZIP) as zf:
        atlases = {}
        for ai in range(4):
            with zf.open(f"Knight/atlas{ai}.png") as f:
                atlases[ai] = Image.open(f).convert("RGBA")
        with zf.open("Knight Slash Cln/atlas0.png") as f:
            slash_sheet = Image.open(f).convert("RGBA")
        with zf.open("EnemyHitEffects/atlas0.png") as f:
            hit_sheet = Image.open(f).convert("RGBA")
        with zf.open("Compass Icon Cln/atlas0.png") as f:
            compass_sheet = Image.open(f).convert("RGBA")
        with zf.open("Texture2D/sactx-1-2048x2048-BC7-Hornet-5bdf1644.png") as f:
            hornet_sheet = Image.open(f).convert("RGBA")

    # 1. Extract all character frames — ALWAYS record ORIGINAL unresized height BEFORE any atlas clamp!
    #    This guarantees 100% CONSTANT HEAD SIZE across Idle, Run, Jump, Fall, Slash, Dash, DoubleJump & Harpoon!
    frame_list = []       # [(clipName, localIdx, uniqueName, PIL.Image, orig_h)]
    clip_ranges = []      # [(clipName, startIdx, count, fps, loop, loopStart)]
    for cname, fps, loop, loop_start, specs in CLIPS:
        start_idx = len(frame_list)
        for li, (cid, rot_deg, flip_h) in enumerate(specs):
            ai, x0, y0, x1, y1 = catalog[cid]
            # Extra generous sparkle radius for Heal magic circles, Flame-wing DoubleJump, Dash, Slashes & Cast/Parry!
            sr = 70 if cname in ("Heal", "DoubleJump", "Dash", "SlashSide1", "SlashSide2", "Parry", "CastSkill") else 42
            sp = clean_sprite_from_box(atlases[ai], (x0, y0, x1, y1), rot_deg, flip_h, sr)
            orig_h = float(sp.height)
            # Only downscale texture pixels if gigantic (>280px), while keeping true world heightRatio from orig_h!
            if sp.width > 280 or sp.height > 280:
                sc = min(280.0 / sp.width, 280.0 / sp.height)
                sp = sp.resize((max(1, int(round(sp.width * sc))), max(1, int(round(sp.height * sc)))), Image.LANCZOS)
            frame_list.append((cname, li, f"{cname}_{li}", sp, orig_h))
        clip_ranges.append((cname, start_idx, len(specs), fps, loop, loop_start))

    # Clawline extra hero clips (strictly native upright, facing LEFT, extracted from exact regions)
    for cname, fps, loop, loop_start, regions in HARPOON_HERO_REGIONS:
        start_idx = len(frame_list)
        for li, (box, sr, pad) in enumerate(regions):
            sp = clean_region_exact(atlases[0], box, sr, pad)
            orig_h = float(sp.height)
            if sp.width > 280 or sp.height > 280:
                sc = min(280.0 / sp.width, 280.0 / sp.height)
                sp = sp.resize((max(1, int(round(sp.width * sc))), max(1, int(round(sp.height * sc)))), Image.LANCZOS)
            frame_list.append((cname, li, f"{cname}_{li}", sp, orig_h))
        clip_ranges.append((cname, start_idx, len(regions), fps, loop, loop_start))

    # Measure Idle ORIGINAL reference height — LOCKED to original 6-frame Idle median (219.0px) so all other clips keep exact 1:1 scale!
    idle_ref_h = 219.0
    print(f"Extracted {len(frame_list)} frames across {len(clip_ranges)} clips! Locked Idle orig ref height = {idle_ref_h:.1f}px")

    # 2. Shelf-pack all frames cleanly into 2048x2048 yimu_hero_atlas.png
    ATLAS_W, ATLAS_H = 2048, 2048
    PAD = 8
    hero_atlas = Image.new("RGBA", (ATLAS_W, ATLAS_H), (0, 0, 0, 0))
    indexed = list(enumerate(frame_list))
    placements = [None] * len(frame_list)
    cx, cy, sh = PAD, PAD, 0
    for idx, (cname, li, uname, sp, orig_h) in sorted(indexed, key=lambda kv: kv[1][3].height, reverse=True):
        if cx + sp.width + PAD > ATLAS_W:
            cx = PAD
            cy += sh + PAD
            sh = 0
        if cy + sp.height + PAD > ATLAS_H:
            raise RuntimeError(f"Hero atlas overflow at {uname} ({sp.size}) y={cy}")
        hero_atlas.paste(sp, (cx, cy))
        ax, fy = measure_character_anchors(sp)
        ax = ANCHOR_X_OVERRIDES.get(uname, ax)
        u0 = (cx + 0.5) / ATLAS_W
        v0 = (cy + 0.5) / ATLAS_H
        u1 = (cx + sp.width - 0.5) / ATLAS_W
        v1 = (cy + sp.height - 0.5) / ATLAS_H
        asp = sp.width / float(sp.height)
        hr = orig_h / max(1.0, idle_ref_h)
        placements[idx] = (uname, u0, v0, u1, v1, asp, ax, fy, hr)
        cx += sp.width + PAD
        sh = max(sh, sp.height)

    hero_atlas.save(OUT_HERO_ATLAS, optimize=True)
    print(f"Saved {OUT_HERO_ATLAS} ({os.path.getsize(OUT_HERO_ATLAS) // 1024} KB, used height={cy + sh + PAD}px / 2048)")

    # 3. Extract 亦木 Hand-Painted VFX & Map Compass Atlas (1024x1024)
    # Slash sheet is 512x1024:
    #   - Top-left U-arc (x=0..115, y=280..500)      -> SlashArcVert (U-shaped vertical flame arc!)
    #   - Mid-left U-arc (x=165..265, y=450..660)    -> SlashArcUp
    #   - Lower-mid crescent (x=0..270, y=670..815)  -> SlashArcSide (wide horizontal crescent!)
    #   - Bottom huge crescent (x=0..430, y=810..1024) -> SlashArcHeavy (epic finisher flame crescent!)
    #   - Right vertical lance (x=420..512, y=275..520) -> SlashThrust (rotated 90° -> horizontal lance!)
    # EnemyHitEffects (2048x4096):
    #   - Starburst flare (x=1280..1620, y=540..880) -> HitSpark0
    #   - Radiant cross-flare (x=1120..1850, y=3540..4096) -> HitSpark1
    # Knight/atlas0:
    #   - Green vine & gold sparkle ring (x=2360..2830, y=800..1330) -> VineFlameRing
    #   - Fiery burst explosion (0_167 from catalog) -> FlameExplosion
    # Compass Icon Cln (128x256):
    #   - Top 亦木 head (0, 0, 128, 86), rotated 90° CW -> upright adorable red-eared 亦木 head!
    vfx_items = [
        ("SlashArcSide",   tight_crop_vfx(slash_sheet.crop((0, 665, 275, 815)))),
        ("SlashArcHeavy",  tight_crop_vfx(slash_sheet.crop((0, 812, 435, 1024)))),
        ("SlashArcVert",   tight_crop_vfx(slash_sheet.crop((0, 275, 118, 505)))),
        ("SlashThrust",    tight_crop_vfx(slash_sheet.crop((420, 270, 512, 520)).transpose(Image.ROTATE_90))),
        ("HitSpark0",      clean_sprite_from_box(hit_sheet, (1290, 560, 1595, 865), 0, False, 24)),
        ("HitSpark1",      clean_sprite_from_box(hit_sheet, (1080, 3660, 1850, 4050), 0, False, 30)),
        ("VineFlameRing",  clean_sprite_from_box(atlases[0], (2380, 900, 2810, 1340), 0, False, 28)),
        ("FlameExplosion", clean_sprite_from_box(atlases[0], tuple(catalog["0_167"][1:]), 0, False, 60)),
        ("CompassHead",    tight_crop_vfx(compass_sheet.crop((0, 0, 128, 86)).transpose(Image.ROTATE_90))),
        # Real Silksong White Radial Dash Burst (ref 00:57.2) & Blazing Flame Spear Streak (ref 00:46.6, 00:56.2)!
        ("DashBurst",      clean_sprite_from_box(atlases[0], tuple(catalog["0_106"][1:]), 0, False, 30)),
        ("HarpoonFlame",   clean_sprite_from_box(atlases[1], tuple(catalog["1_375"][1:]), 0, False, 30)),
        # Clawline silk/needle VFX (native orientation pre-adjusted to match drawYimuVfx / drawYimuVfxSpan usage)
        ("ThrownNeedle",       clean_region_exact(hornet_sheet, (525, 1025, 755, 1070), 6, 2, flip_h=True)),
        ("ThrownNeedleMotion", clean_region_exact(hornet_sheet, (240, 700, 465, 730), 10, 2, flip_h=True)),
        ("GoldSilkCore",       clean_region_exact(atlases[0], (2390, 2015, 2805, 2042), 8, 2)),
        ("GoldSilkSparkleA",   clean_region_exact(atlases[0], (2390, 1712, 2800, 1749), 30, 2, min_keep_area=4)),
        ("GoldSilkSparkleB",   clean_region_exact(atlases[0], (2390, 2183, 2825, 2222), 30, 2, min_keep_area=4)),
    ]
    # Normalize large VFX sizes cleanly to fit 1024x1024 with generous quality
    vfx_sized = []
    for vname, vim in vfx_items:
        max_dim = 320 if vname in ("SlashArcHeavy", "VineFlameRing", "HitSpark1") else 240
        if vname in HARPOON_VFX_KEEP_NATIVE:
            max_dim = max(vim.width, vim.height)
        if vim.width > max_dim or vim.height > max_dim:
            sc = min(max_dim / vim.width, max_dim / vim.height)
            vim = vim.resize((max(1, int(round(vim.width * sc))), max(1, int(round(vim.height * sc)))), Image.LANCZOS)
        vfx_sized.append((vname, vim))

    VFX_W, VFX_H = 1024, 1024
    vfx_atlas = Image.new("RGBA", (VFX_W, VFX_H), (0, 0, 0, 0))
    vfx_rects = {}
    vx, vy, vsh = 10, 10, 0
    for vname, vim in sorted(vfx_sized, key=lambda kv: kv[1].height, reverse=True):
        if vx + vim.width + 10 > VFX_W:
            vx = 10
            vy += vsh + 10
            vsh = 0
        if vy + vim.height + 10 > VFX_H:
            raise RuntimeError(f"VFX atlas overflow at {vname} ({vim.size}) y={vy}")
        vfx_atlas.paste(vim, (vx, vy))
        vfx_rects[vname] = (
            (vx + 0.5) / VFX_W, (vy + 0.5) / VFX_H,
            (vx + vim.width - 0.5) / VFX_W, (vy + vim.height - 0.5) / VFX_H,
            vim.width / float(vim.height)
        )
        vx += vim.width + 10
        vsh = max(vsh, vim.height)

    vfx_atlas.save(OUT_VFX_ATLAS, optimize=True)
    print(f"Saved {OUT_VFX_ATLAS} ({os.path.getsize(OUT_VFX_ATLAS) // 1024} KB)")

    # 4. Write C++ header app/src/main/cpp/yimu_anim_data.h
    lines = [
        "#pragma once",
        "// Auto-generated by tools/build_yimu_atlases.py — DO NOT EDIT MANUALLY",
        "",
        "namespace gd {",
        "",
        "enum class YimuClipId : int {",
    ]
    for ci, (cname, _, _, _, _, _) in enumerate(clip_ranges):
        lines.append(f"    {cname} = {ci},")
    lines += [
        "    Count",
        "};",
        "",
        "enum class YimuVfxId : int {",
    ]
    for vi, (vname, _) in enumerate(vfx_items):
        lines.append(f"    {vname} = {vi},")
    lines += [
        "    Count",
        "};",
        "",
        "struct YimuFrameRect {",
        "    float u0, v0, u1, v1;",
        "    float aspect;      // width / height",
        "    float anchorX;     // normalized character body center X (0..1)",
        "    float footY;       // normalized paws/feet ground line Y (0..1)",
        "    float heightRatio; // relative height vs Idle median",
        "};",
        "",
        "struct YimuClipMeta {",
        "    int startFrame;",
        "    int frameCount;",
        "    float fps;",
        "    bool loop;",
        "    int loopStart;     // frame offset to loop from (e.g. Heal loops frames 2..4!)",
        "};",
        "",
        "struct YimuVfxRect {",
        "    float u0, v0, u1, v1;",
        "    float aspect;",
        "};",
        "",
        f"constexpr int kYimuTotalFrames = {len(placements)};",
        "",
        "inline const YimuClipMeta& getYimuClipMeta(YimuClipId clip) {",
        "    static constexpr YimuClipMeta kClips[static_cast<int>(YimuClipId::Count)] = {",
    ]
    for cname, sidx, cnt, fps, loop, lstart in clip_ranges:
        lines.append(f"        {{{sidx:2d}, {cnt:2d}, {fps:5.1f}f, {'true ' if loop else 'false'}, {lstart}}}, // {cname}")
    lines += [
        "    };",
        "    int i = static_cast<int>(clip);",
        "    if (i < 0 || i >= static_cast<int>(YimuClipId::Count)) i = 0;",
        "    return kClips[i];",
        "}",
        "",
        "inline const YimuFrameRect& getYimuFrameRect(int frameIndex) {",
        f"    static constexpr YimuFrameRect kFrames[{len(placements)}] = {{",
    ]
    for uname, u0, v0, u1, v1, asp, ax, fy, hr in placements:
        lines.append(f"        {{{u0:.6f}f, {v0:.6f}f, {u1:.6f}f, {v1:.6f}f, {asp:.5f}f, {ax:.4f}f, {fy:.4f}f, {hr:.4f}f}}, // {uname}")
    lines += [
        "    };",
        f"    if (frameIndex < 0 || frameIndex >= {len(placements)}) frameIndex = 0;",
        "    return kFrames[frameIndex];",
        "}",
        "",
        "inline const YimuVfxRect& getYimuVfxRect(YimuVfxId id) {",
        "    static constexpr YimuVfxRect kVfx[static_cast<int>(YimuVfxId::Count)] = {",
    ]
    for vname, _ in vfx_items:
        u0, v0, u1, v1, asp = vfx_rects[vname]
        lines.append(f"        {{{u0:.6f}f, {v0:.6f}f, {u1:.6f}f, {v1:.6f}f, {asp:.5f}f}}, // {vname}")
    lines += [
        "    };",
        "    int i = static_cast<int>(id);",
        "    if (i < 0 || i >= static_cast<int>(YimuVfxId::Count)) i = 0;",
        "    return kVfx[i];",
        "}",
        "",
        "} // namespace gd",
        "",
    ]
    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"Wrote {OUT_HEADER}")

    # 5. Render 2 crisp visual QA sheets showing all clips + anchor crosshairs!
    def render_clip_qa(clip_slice, out_png):
        max_cols = 6
        CELL = 132
        LABEL_W = 135
        rows = len(clip_slice)
        sheet = Image.new("RGBA", (LABEL_W + max_cols * CELL, rows * CELL), (14, 22, 36, 255))
        draw = ImageDraw.Draw(sheet)
        for ri, (cname, sidx, cnt, fps, loop, lstart) in enumerate(clip_slice):
            ry = ri * CELL
            draw.line([(0, ry), (sheet.width, ry)], fill=(40, 62, 86, 255), width=1)
            draw.text((8, ry + 14), f"{cname}\n{cnt}f @ {fps:.0f}fps", fill=(255, 226, 118, 255))
            # Draw green horizontal baseline across entire row to inspect foot alignment!
            base_y = ry + CELL - 16
            draw.line([(LABEL_W, base_y), (sheet.width, base_y)], fill=(45, 160, 120, 120), width=1)
            for li in range(cnt):
                sp = frame_list[sidx + li][3]
                _, _, _, _, _, asp, ax, fy, hr = placements[sidx + li]
                cx_cell = LABEL_W + li * CELL + CELL // 2
                # Draw at TRUE in-game heightRatio (constant 1:1 Silksong head scale across all 26 clips!)
                base_idle_px = 72.0
                nh = max(1, int(round(base_idle_px * hr)))
                nw = max(1, int(round(nh * asp)))
                if nw > CELL - 6 or nh > CELL - 10:
                    s_fit = min((CELL - 6) / nw, (CELL - 10) / nh)
                    nw, nh = max(1, int(round(nw * s_fit))), max(1, int(round(nh * s_fit)))
                px = int(round(cx_cell - ax * nw))
                py = int(round(base_y - fy * nh))
                draw.line([(cx_cell, ry + 4), (cx_cell, ry + CELL - 4)], fill=(50, 90, 130, 80), width=1)
                sheet.alpha_composite(sp.resize((nw, nh), Image.LANCZOS), (px, py))
        sheet.convert("RGB").save(out_png)

    render_clip_qa(clip_ranges[:12], os.path.join(QA_DIR, "yimu_24clips_qa_p1.png"))
    render_clip_qa(clip_ranges[12:], os.path.join(QA_DIR, "yimu_24clips_qa_p2.png"))

    # VFX QA preview on dark slate
    vqa = Image.new("RGBA", (512, 512), (14, 22, 36, 255))
    vqa.alpha_composite(vfx_atlas.resize((512, 512), Image.LANCZOS))
    vqa.convert("RGB").save(os.path.join(QA_DIR, "yimu_vfx_qa.png"))
    print(f"Saved {len(clip_ranges)}-clip + VFX visual QA sheets!")


if __name__ == "__main__":
    main()
