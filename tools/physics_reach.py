#!/usr/bin/env python3
"""
Glimmerdeep Dual-Scale Physics & Action-Chain Macro Reachability Simulator.

Performance architecture (state-explosion free + geometry caching):
  - BFS nodes are ONLY stable stance cells:
      1) Ground-standable cells `standable` (C++ onGround resets canAirDash & canDoubleJump, game_player.cpp:232-236).
      2) Wall-adjacent cells (non-solid, non-hazard cell touching a non-OneWay solid wall) with 1 bit `dj_avail`
         (whether double jump is still unused). Wall slides / wall jumps refresh canAirDash (lines 518 & 548).
  - Pure geometric action outcomes (jump/doubleJump/dash/wallJump/pogo/mushroom/harpoon/platform/updraft trajectories
    -> stance-to-stance targets + traversed body-center cells) are pre-integrated physics templates and CACHED per
    (room geometry signature = broken groups + active gate flags, node). Fixpoint passes reuse cached macro outcomes
    for unchanged rooms in O(1) instead of re-integrating trajectories.
  - Non-geometric side effects (has_slam group breaking, lever activation, butterfly hacking, exit transitions) are
    evaluated outside the geometry cache so stateful world changes always propagate.

Exact C++ values & rules (no hand-copied jump heights):
  - PhysicsConfig defaults parsed from app/src/main/cpp/math_types.h (baseline runSpeed=295, jumpVel=635, gravity=1650, dashSpeed=780).
  - Handheld preset from save_manager.cpp CFG_V2 mapping (runSpeed=400, jumpVel=700, gravity=1650, dashSpeed=900);
    other fields (doubleJumpVel=715, dashDuration=0.165, wallJump 278/600, pogo 575) shared with PhysicsConfig.
  - Collider halfW=10, halfH=14 (HeroState kWidth=20, kHeight=28), fixed dt=1/120s.
  - Gravity order in C++ game_player.cpp: jump input sets vel.y before line 570 gravity update, then moveAndCollidePlayer:
      g = gravity * (apexGravityMult if abs(vy) < apexThreshold else 1.0); vy = min(maxFallSpeed, vy + g*dt); pos += vel*dt.
  - Wall jump (initial, no ability needed): vel = {-kickWallDir*wallJumpVx, -wallJumpVy}, refreshes canAirDash (lines 544-548).
  - Air dash requires hasAirDash (line 484): horizontal dashSpeed for dashDuration with vy=0 (line 324).
  - Double jump requires hasDoubleJump & canDoubleJump: vy = -doubleJumpVel (line 558).
  - Pogo on 'O' (PogoBud) via down-slash: vy = -pogoVel, refreshes canAirDash & canDoubleJump (lines 911-912).
  - Mushroom 'M' (BounceMushroom): touch -> vy = -jumpVel*1.28, refreshes both (line 782-783).
  - Clawline (SilkHarpoon) unlocked & equipped from start (player_data.cpp:110, player_data.h:50), pure horizontal:
      Extending hover dir*55, needle 2800 px/s up to kHarpoonMaxDist (248), needle mask kHarpoonSolid|PogoAnchor
      (passes '-' OneWay, 'D' SpiritNode, 'M'; hits '#', '%', unbroken 'B'/'F', '/', '\\', closed @GATE, 'O' PogoBud; side margin 12px).
      Zipping 1480 px/s toward tip until dist < 24 or zipTimer >= 0.24s or pinned (<sqrt(1.5) px/step for non-bud -> wall).
      Exit: bud -> (dir*155, -445) + refresh both; wall -> (0, 8) + refresh dash only; air -> (dir*175, -45) + no refresh.
  - Spirit Butterfly hacking (game_player.cpp:1156-1243): butterfly flies with kButterflySolid collision (passes SpiritVent '%'
    and OneWay '-', blocked by '#' and unbroken 'B'/'F' and closed gates), within kButterflyMaxDist=540px of body; must reach
    within +/-1 tile of an unhacked 'D' node. Uses exact nodeLinks (explicit @LINK vs default box).
  - Pickups: altars unlock radius 34px (line 689), collectibles radius 28px (line 708); tile half-diagonal is 22.6px, so a
    collectible/altar tile is credited iff the player's body-center cell visits THAT tile (no 45px diagonal false credit).

Conservative approximations (green gates never replace slot-3 device playtests):
  - Spike down-slash and moving enemies are NOT used as required pogo bridges (damage-free routes only).
  - @ARENA assumed winnable once inner trigger box is entered (combat difficulty not simulated); @CRUMBLE frame timing and
    exact @PLAT phase positions approximated (platform stand cells ride-connected to endpoints).
"""

from __future__ import annotations

import math
import re
from collections import deque
from pathlib import Path

TILE = 32.0
HALF_W = 10.0
HALF_H = 14.0
DT = 1.0 / 120.0

CPP_DIR = Path(__file__).resolve().parent.parent / "app" / "src" / "main" / "cpp"


def load_baseline_physics() -> dict[str, float]:
    path = CPP_DIR / "math_types.h"
    defaults = {
        "runSpeed": 295.0, "groundAccel": 2800.0, "groundDecel": 3100.0,
        "airAccel": 2000.0, "airDecel": 1200.0, "gravity": 1650.0, "maxFallSpeed": 680.0,
        "jumpVel": 635.0, "doubleJumpVel": 715.0, "jumpCutMult": 0.46,
        "coyoteTime": 0.105, "jumpBuffer": 0.125, "apexThreshold": 95.0, "apexGravityMult": 0.58,
        "wallSlideSpeed": 88.0, "wallJumpVx": 278.0, "wallJumpVy": 600.0,
        "dashSpeed": 780.0, "dashDuration": 0.165, "dashCooldown": 0.24,
        "pogoVel": 575.0, "slamSpeed": 860.0,
    }
    if path.exists():
        txt = path.read_text(encoding="utf-8")
        m = re.search(r"struct\s+PhysicsConfig\s*\{(.*?)\n\s*\};", txt, re.S)
        if m:
            for fm in re.finditer(r"float\s+(\w+)\s*=\s*([0-9.]+)f", m.group(1)):
                defaults[fm.group(1)] = float(fm.group(2))
    return defaults


def get_physics_preset(name: str) -> dict[str, float]:
    cfg = load_baseline_physics()
    if name == "baseline":
        return cfg
    if name == "handheld":
        cfg["runSpeed"] = 400.0
        cfg["jumpVel"] = 700.0
        cfg["gravity"] = 1650.0
        cfg["dashSpeed"] = 900.0
        return cfg
    raise ValueError(f"Unknown physics preset: {name}")


def _load_named_constant(rel_path: str, const_name: str, fallback: float) -> float:
    p = CPP_DIR / rel_path
    if p.exists():
        m = re.search(rf"{re.escape(const_name)}\s*=\s*([0-9.]+)f", p.read_text(encoding="utf-8"))
        if m:
            return float(m.group(1))
    return fallback


K_HARPOON_MAX_DIST = _load_named_constant("game/hero/hero_state.h", "kHarpoonMaxDist", 248.0)
K_BUTTERFLY_MAX_PX = _load_named_constant("game/hero/hero_state.h", "kButterflyMaxDist", 540.0)


class ActionMacro:
    __slots__ = ("chunks", "origin_type", "wall_side", "name", "dj_consumed_at")

    def __init__(self, chunks, origin_type, wall_side, name, dj_consumed_at):
        self.chunks = chunks
        self.origin_type = origin_type
        self.wall_side = wall_side
        self.name = name
        self.dj_consumed_at = dj_consumed_at


def _build_macro_from_trace(cfg: dict[str, float], trace_fn, max_time: float,
                            origin_type: str = "ground", wall_side: int = 0,
                            name: str = "", chunk_steps: int = 3,
                            dj_trigger_step: int | None = None) -> ActionMacro:
    x, y = 0.0, 0.0
    chunks: list = []
    cur_rows: dict[int, int] = {}
    cur_samples: list[tuple[int, int]] = []
    steps = int(math.ceil(max_time / DT))
    chunk_idx = 0
    dj_chunk_idx = None
    inv_t = 1.0 / TILE

    for step in range(steps):
        vx, vy = trace_fn(step, x, y, step == 0)
        x += vx * DT
        y += vy * DT

        eps = 0.02
        dx0 = math.ceil((x - HALF_W + eps) * inv_t - 0.5)
        dx1 = math.ceil((x + HALF_W - eps) * inv_t + 0.5) - 1
        dr0 = math.ceil((y - HALF_H + eps) * inv_t - 0.5)
        dr1 = math.ceil((y + HALF_H - eps) * inv_t + 0.5) - 1

        for dr_t in range(dr0, dr1 + 1):
            m = cur_rows.get(dr_t, 0)
            for dx_t in range(dx0, dx1 + 1):
                m |= (1 << (32 + dx_t))
            cur_rows[dr_t] = m

        dc = math.floor(x * inv_t + 0.5)
        dr_b = math.floor(y * inv_t + 0.5)
        if (dc, dr_b) not in cur_samples:
            cur_samples.append((dc, dr_b))

        if (step + 1) % chunk_steps == 0 or step == steps - 1:
            chunks.append((cur_rows, cur_samples))
            if dj_trigger_step is not None and dj_chunk_idx is None and step >= dj_trigger_step:
                dj_chunk_idx = chunk_idx
            cur_rows, cur_samples = {}, []
            chunk_idx += 1

        if step > 72 and y > 32.0 * TILE:
            break

    return ActionMacro(chunks, origin_type, wall_side, name, dj_chunk_idx)


def build_action_library(cfg: dict[str, float], has_dash: bool, has_dj: bool) -> dict[str, list[ActionMacro]]:
    run_spd = cfg["runSpeed"]
    gravity = cfg["gravity"]
    apex_thr = cfg["apexThreshold"]
    apex_mult = cfg["apexGravityMult"]
    max_fall = cfg["maxFallSpeed"]
    dt = DT

    def grav(vy: float) -> float:
        g = gravity * (apex_mult if abs(vy) < apex_thr else 1.0)
        return min(max_fall, vy + g * dt)

    lib: dict[str, list[ActionMacro]] = {
        "ground": [], "ground_dash": [], "ground_dj": [], "ground_dj_dash": [],
        "mushroom": [], "pogo": [],
        "wall_kick": [], "wall_return": [], "wall_dj": [], "wall_dash": [], "wall_dj_dash": [],
        "fall": [], "hz_bud_exit": [], "hz_wall_exit": [], "hz_air_exit": [],
    }

    for s, mults in ((0, (0.0,)), (-1, (0.55, 1.0)), (1, (0.55, 1.0))):
        for mult in mults:
            vt = s * mult * run_spd

            def make_gj(vt):
                st = {"vy": -cfg["jumpVel"]}
                def fn(step, _x, _y, _init):
                    v = -cfg["jumpVel"] if step == 0 else st["vy"]
                    st["vy"] = grav(v)
                    return vt, st["vy"]
                return fn

            lib["ground"].append(_build_macro_from_trace(cfg, make_gj(vt), 1.1, name=f"gj_{s}_{mult}"))

    for s in (-1, 0, 1):
        vt = s * 0.6 * run_spd

        def make_mush(vt):
            st = {"vy": -cfg["jumpVel"] * 1.28}
            def fn(step, _x, _y, _init):
                st["vy"] = (-cfg["jumpVel"] * 1.28) if step == 0 else grav(st["vy"])
                return vt, st["vy"]
            return fn

        lib["mushroom"].append(_build_macro_from_trace(cfg, make_mush(vt), 1.25, name=f"mush_{s}"))

    for s in (-1, 0, 1):
        vt = s * 0.55 * run_spd

        def make_pogo(vt):
            st = {"vy": -cfg["pogoVel"]}
            def fn(step, _x, _y, _init):
                st["vy"] = (-cfg["pogoVel"]) if step == 0 else grav(st["vy"])
                return vt, st["vy"]
            return fn

        lib["pogo"].append(_build_macro_from_trace(cfg, make_pogo(vt), 1.05, name=f"pogo_{s}"))

    if has_dash:
        dspd = cfg["dashSpeed"]
        ddur = cfg["dashDuration"]
        d_steps = int(round(ddur / dt))
        for s in (-1, 1):
            for delay in (0.08, 0.26):
                vt = s * run_spd * 0.8

                def make_gd(vt, d, delay_s):
                    st = {"vy": -cfg["jumpVel"]}
                    delay_steps = int(round(delay_s / dt))
                    def fn(step, _x, _y, _init):
                        rel = step - delay_steps
                        if rel < 0:
                            v = -cfg["jumpVel"] if step == 0 else st["vy"]
                            st["vy"] = grav(v)
                            return vt, st["vy"]
                        if rel < d_steps:
                            return d * dspd, 0.0
                        st["vy"] = grav(st["vy"])
                        return d * min(run_spd, dspd), st["vy"]
                    return fn

                lib["ground_dash"].append(_build_macro_from_trace(cfg, make_gd(vt, s, delay), 1.15,
                                                                 name=f"gd_{s}_{delay}"))

    if has_dj:
        djv = cfg["doubleJumpVel"]
        for s, mults in ((0, (0.0,)), (-1, (0.6, 1.0)), (1, (0.6, 1.0))):
            for mult in mults:
                for t_dj in (0.14, 0.30, 0.46):
                    vt = s * mult * run_spd
                    dj_step = int(round(t_dj / dt))

                    def make_gdj(vt, dj_s):
                        st = {"vy": -cfg["jumpVel"]}
                        def fn(step, _x, _y, _init):
                            v = (-djv if step == dj_s else (-cfg["jumpVel"] if step == 0 else st["vy"]))
                            st["vy"] = grav(v)
                            return vt, st["vy"]
                        return fn

                    lib["ground_dj"].append(_build_macro_from_trace(cfg, make_gdj(vt, dj_step), 1.25,
                                                                   name=f"gdj_{s}_{mult}_{t_dj}",
                                                                   dj_trigger_step=dj_step))

    if has_dj and has_dash:
        djv = cfg["doubleJumpVel"]
        dspd = cfg["dashSpeed"]
        ddur = cfg["dashDuration"]
        d_steps = int(round(ddur / dt))
        for s in (-1, 1):
            for t_dj, t_dash in ((0.18, 0.42), (0.32, 0.58)):
                vt = s * run_spd
                dj_step = int(round(t_dj / dt))
                dash_step = int(round(t_dash / dt))

                def make_gdjd(vt, dj_s, dash_s):
                    st = {"vy": -cfg["jumpVel"]}
                    def fn(step, _x, _y, _init):
                        rel = step - dash_s
                        if 0 <= rel < d_steps:
                            return s * dspd, 0.0
                        v = (-djv if step == dj_s else (-cfg["jumpVel"] if step == 0 else st["vy"]))
                        st["vy"] = grav(v)
                        return vt, st["vy"]
                    return fn

                lib["ground_dj_dash"].append(_build_macro_from_trace(cfg, make_gdjd(vt, dj_step, dash_step), 1.4,
                                                                   name=f"gdjd_{s}_{t_dj}_{t_dash}",
                                                                   dj_trigger_step=dj_step))

    wvx = cfg["wallJumpVx"]
    wvy = cfg["wallJumpVy"]
    lock_t = 0.082

    for wall_side in (-1, 1):
        kd = -wall_side

        def make_wk(kd):
            st = {"vy": -wvy}
            def fn(step, _x, _y, _init):
                v = -wvy if step == 0 else st["vy"]
                st["vy"] = grav(v)
                return kd * wvx, st["vy"]
            return fn

        def make_wret(kd):
            st = {"vx": kd * wvx, "vy": -wvy}
            def fn(step, _x, _y, _init):
                v = -wvy if step == 0 else st["vy"]
                st["vy"] = grav(v)
                if step * dt < lock_t:
                    st["vx"] = kd * wvx
                else:
                    st["vx"] -= kd * cfg["airAccel"] * dt
                return st["vx"], st["vy"]
            return fn

        lib["wall_kick"].append(_build_macro_from_trace(cfg, make_wk(kd), 1.05, "wall", wall_side, f"wk_{wall_side}"))
        lib["wall_return"].append(_build_macro_from_trace(cfg, make_wret(kd), 0.9, "wall", wall_side, f"wret_{wall_side}"))

        if has_dj:
            djv = cfg["doubleJumpVel"]
            for t_dj in (0.12, 0.28):
                dj_step = int(round(t_dj / dt))

                def make_wdj(kd, dj_s):
                    st = {"vy": -wvy}
                    def fn(step, _x, _y, _init):
                        v = (-djv if step == dj_s else (-wvy if step == 0 else st["vy"]))
                        st["vy"] = grav(v)
                        vx_t = kd * (wvx if step < int(lock_t / dt) else run_spd * 0.85)
                        return vx_t, st["vy"]
                    return fn

                lib["wall_dj"].append(_build_macro_from_trace(cfg, make_wdj(kd, dj_step), 1.2, "wall", wall_side,
                                                             f"wdj_{wall_side}_{t_dj}", dj_trigger_step=dj_step))

        if has_dash:
            dspd = cfg["dashSpeed"]
            ddur = cfg["dashDuration"]
            d_steps = int(round(ddur / dt))
            for delay in (0.06, 0.22):
                dash_step = int(round(delay / dt))

                def make_wdash(kd, dash_s):
                    st = {"vy": -wvy}
                    def fn(step, _x, _y, _init):
                        rel = step - dash_s
                        if 0 <= rel < d_steps:
                            return kd * dspd, 0.0
                        v = -wvy if step == 0 else st["vy"]
                        st["vy"] = grav(v)
                        return kd * min(run_spd, dspd * 0.8), st["vy"]
                    return fn

                lib["wall_dash"].append(_build_macro_from_trace(cfg, make_wdash(kd, dash_step), 1.15, "wall", wall_side,
                                                               f"wdash_{wall_side}_{delay}"))

        if has_dj and has_dash:
            djv = cfg["doubleJumpVel"]
            dspd = cfg["dashSpeed"]
            ddur = cfg["dashDuration"]
            d_steps = int(round(ddur / dt))
            dj_step = int(round(0.14 / dt))
            dash_step = int(round(0.38 / dt))

            def make_wdjd(kd):
                st = {"vy": -wvy}
                def fn(step, _x, _y, _init):
                    rel = step - dash_step
                    if 0 <= rel < d_steps:
                        return kd * dspd, 0.0
                    v = (-djv if step == dj_step else (-wvy if step == 0 else st["vy"]))
                    st["vy"] = grav(v)
                    return kd * run_spd * 0.85, st["vy"]
                return fn

            lib["wall_dj_dash"].append(_build_macro_from_trace(cfg, make_wdjd(kd), 1.3, "wall", wall_side,
                                                              f"wdjd_{wall_side}", dj_trigger_step=dj_step))

    for s in (-1, 0, 1):
        vt = s * 0.6 * run_spd

        def make_fall(vt):
            st = {"vy": 20.0}
            def fn(step, _x, _y, _init):
                st["vy"] = 20.0 if step == 0 else grav(st["vy"])
                return vt, st["vy"]
            return fn

        lib["fall"].append(_build_macro_from_trace(cfg, make_fall(vt), 0.9, "fall", 0, f"fall_{s}"))

    for s in (-1, 1):
        def make_hze(vx0, vy0):
            st = {"vy": vy0}
            def fn(step, _x, _y, _init):
                st["vy"] = (vy0 + cfg["gravity"] * dt) if step == 0 else grav(st["vy"])
                return vx0, st["vy"]
            return fn

        lib["hz_bud_exit"].append(_build_macro_from_trace(cfg, make_hze(s * 155.0, -445.0), 1.0, "ground", 0,
                                                         f"hze_bud_{s}"))
        lib["hz_air_exit"].append(_build_macro_from_trace(cfg, make_hze(s * 175.0, -45.0), 0.95, "ground", 0,
                                                         f"hze_air_{s}"))

    def make_hzw():
        st = {"vy": 8.0}
        def fn(step, _x, _y, _init):
            st["vy"] = (8.0 + cfg["gravity"] * dt) if step == 0 else grav(st["vy"])
            return 0.0, st["vy"]
        return fn

    lib["hz_wall_exit"].append(_build_macro_from_trace(cfg, make_hzw(), 0.9, "ground", 0, "hze_wall"))
    return lib


def to_world_col_mask(template_mask: int, origin_col: int, dc_shift: int = 0) -> int:
    """Shift template col_mask (bit position 32+dx represents relative column offset dx, where dx can be negative!)
    so bit (32+dx) lands at absolute room column bit (origin_col + dc_shift + dx)."""
    shift = (origin_col + dc_shift) - 32
    return (template_mask << shift) if shift >= 0 else (template_mask >> (-shift))


def apply_macro_collect(tpl: ActionMacro, res_mask: int,
                        dc_shift: int, dr_shift: int,
                        solid_rows: list[int], rows: int, cols: int,
                        r: int, c: int,
                        standable_fn, wall_solid_fn, hazard_fn,
                        grounds_out: set, walls_out: dict, pass_out: set) -> None:
    """Evaluate a macro template against room geometry and collect stance transitions into sets (no side effects)."""
    dj_cut = tpl.dj_consumed_at
    prev_safe_dc, prev_safe_dr = 0, 0

    for chunk_i, (rows_dict, samples) in enumerate(tpl.chunks):
        blocked = False
        for dr_off, col_mask in rows_dict.items():
            rr = r + dr_shift + dr_off
            if rr < 0 or rr >= rows:
                blocked = True
                break
            if solid_rows[rr] & to_world_col_mask(col_mask, c, dc_shift):
                blocked = True
                break

        if blocked:
            # Wall-cling candidates MUST lie at the exact row of the last verified collision-free body center
            # (never grant higher rows via +/-1 row offsets), and search horizontally toward the obstacle side.
            ps_c, ps_r = c + dc_shift + prev_safe_dc, r + dr_shift + prev_safe_dr
            cand_cells: set[tuple[int, int]] = {(ps_c, ps_r)}
            # Direction of horizontal travel at impact estimated from this chunk's samples (or symmetric if vertical fall)
            dirs_search = (0, 1, -1)
            if samples:
                dc_last, _ = samples[-1]
                dc0, _ = samples[0]
                if dc_last > dc0:
                    dirs_search = (0, 1, 2)
                elif dc_last < dc0:
                    dirs_search = (0, -1, -2)
            for ddx in dirs_search:
                cand_cells.add((ps_c + ddx, ps_r))

            dj_rem = 1 if ((res_mask & 1) and (dj_cut is None or chunk_i < dj_cut)) else 0
            for cc, rr in cand_cells:
                if rr == ps_r and 1 <= cc < cols - 1 and 0 <= rr < rows:
                    if (solid_rows[rr] & (1 << cc)) or hazard_fn(cc, rr):
                        continue
                    step_dir = 1 if cc >= ps_c else -1
                    clear_run = True
                    for x_cc in range(ps_c, cc + step_dir, step_dir):
                        if x_cc < 0 or x_cc >= cols or (solid_rows[rr] & (1 << x_cc)):
                            clear_run = False
                            break
                    if not clear_run:
                        continue
                    if wall_solid_fn(cc - 1, rr) or wall_solid_fn(cc + 1, rr):
                        if standable_fn(cc, rr):
                            grounds_out.add((cc, rr))
                        else:
                            walls_out[(cc, rr)] = max(walls_out.get((cc, rr), 0), dj_rem)
            return

        for dc, dr_b in samples:
            cc, rr2 = c + dc + dc_shift, r + dr_shift + dr_b
            if 0 <= cc < cols and 0 <= rr2 < rows:
                if not (solid_rows[rr2] & (1 << cc)) and not hazard_fn(cc, rr2):
                    prev_safe_dc, prev_safe_dr = dc, dr_b
                    pass_out.add((cc, rr2))
                    if standable_fn(cc, rr2):
                        grounds_out.add((cc, rr2))


def simulate_world_reach(rooms: dict, grids: dict[str, list[str]],
                         has_dash: bool, has_dj: bool, has_slam: bool,
                         boss1_dead: bool, boss2_dead: bool,
                         directives_map: dict[str, list[tuple[int, str]]] | None,
                         extra_flags: set[str] | None,
                         phys_cfg: dict[str, float],
                         build_topology_fn,
                         levels_dir: Path | None = None):
    """Dual-scale stance-graph reachability with per-room geometry outcome caching."""
    broken_tiles: dict[str, set[tuple[int, int]]] = {rid: set() for rid in grids}
    broken_groups: dict[str, set[int]] = {rid: set() for rid in grids}
    topologies: dict[str, dict] = {}
    directives_raw: dict[str, list[tuple[int, str]]] = {}

    for rid, g in grids.items():
        if directives_map is not None:
            dlist = directives_map.get(rid, [])
        else:
            meta = rooms.get(rid, {})
            fpath = (levels_dir / meta["file"]) if (levels_dir is not None and "file" in meta) else None
            if fpath and Path(fpath).exists():
                dlist = [(0, ln.strip()) for ln in Path(fpath).read_text(encoding="utf-8").splitlines()
                         if ln.startswith("@")]
            else:
                dlist = []
        directives_raw[rid] = dlist
        topologies[rid] = build_topology_fn(g, dlist)

    sim_flags: set[str] = set(extra_flags or set())
    if has_dash:
        sim_flags.add("has_dash")
    if has_dj:
        sim_flags.add("has_doublejump")
    if has_slam:
        sim_flags.add("has_slam")
    if boss1_dead:
        sim_flags.add("boss1_defeated")
    if boss2_dead:
        sim_flags.add("boss2_defeated")

    gate_flags_per_room: dict[str, set[str]] = {}
    plat_stand: dict[str, set[tuple[int, int]]] = {}
    updrafts: dict[str, list[tuple[int, int, int, int]]] = {}
    arenas: dict[str, list] = {}

    for rid, dlist in directives_raw.items():
        g = grids[rid]
        rows, cols = len(g), len(g[0])
        plat_stand[rid] = set()
        updrafts[rid] = []
        arenas[rid] = []
        gate_flags_per_room[rid] = {tup[-1] for tup in topologies[rid]["gates"]}
        for _ln, dline in dlist:
            toks = dline.split()
            cmd = toks[0]
            try:
                if cmd == "@PLAT" and len(toks) >= 8:
                    x1, y1, x2, y2, wt, _ht, _spd = [float(v) for v in toks[1:8]]
                    w_t = max(1, int(round(wt)))
                    for frac in (0.0, 0.33, 0.66, 1.0):
                        px_t = x1 + (x2 - x1) * frac
                        py_t = y1 + (y2 - y1) * frac - 1.0
                        for dx in range(w_t):
                            cc = int(round(px_t)) + dx
                            rr = int(round(py_t))
                            if 0 <= cc < cols and 0 <= rr < rows:
                                plat_stand[rid].add((cc, rr))
                elif cmd == "@UPDRAFT" and len(toks) >= 5:
                    tx, ty, wt, ht = [float(v) for v in toks[1:5]]
                    updrafts[rid].append((int(tx), int(ty), max(1, int(wt)), max(1, int(ht))))
                elif cmd == "@ARENA" and len(toks) >= 6:
                    tx, ty, wt, ht = [float(v) for v in toks[1:5]]
                    cflag = toks[5]
                    arenas[rid].append((tx, ty, wt, ht, cflag))
            except ValueError:
                continue

    lib = build_action_library(phys_cfg, has_dash, has_dj)
    gravity = phys_cfg["gravity"]
    apex_thr = phys_cfg["apexThreshold"]
    apex_mult = phys_cfg["apexGravityMult"]
    max_fall = phys_cfg["maxFallSpeed"]

    start_pos = None
    g1 = grids.get("r1", [])
    for r, row in enumerate(g1):
        for c, ch in enumerate(row):
            if ch == "P":
                start_pos = ("r1", c, r)
    if start_pos is None:
        return set(), set(), set(), broken_tiles

    visited_nodes: set[tuple[str, int, int, int]] = set()
    pass_cells: set[tuple[str, int, int]] = set()
    visited_rooms: set[str] = set()
    reached_items: set[tuple[str, str, int, int]] = set()
    reached_exits: set[tuple[str, str]] = set()

    geo_cache: dict[tuple, dict] = {}

    for _pass in range(14):
        broken_any_new = False
        pass_geo_ver: dict[str, tuple] = {}
        body_solid_rows: dict[str, list[int]] = {}

        for rid, g in grids.items():
            rows, cols = len(g), len(g[0])
            b_rows = [0] * rows
            gates = topologies[rid]["gates"]
            for r in range(rows):
                row_s = 0
                for c in range(cols):
                    ch = g[r][c]
                    in_gate = False
                    for (tx, ty, w, h, odx, ody, flag) in gates:
                        ox = tx + odx if flag in sim_flags else tx
                        oy = ty + ody if flag in sim_flags else ty
                        if ox <= c < ox + w and oy <= r < oy + h:
                            in_gate = True
                            break
                    broken = (c, r) in broken_tiles[rid]
                    if in_gate or (not broken and ch in ("#", "%", "B", "F")):
                        row_s |= (1 << c)
                b_rows[r] = row_s
            body_solid_rows[rid] = b_rows
            pass_geo_ver[rid] = (frozenset(broken_groups[rid]),
                                 tuple(sorted(f for f in sim_flags if f in gate_flags_per_room.get(rid, ()))))

        def compute_harpoon_local(rid: str, c: int, r: int, base_dj: int, hdir: int, b_rows: list[int],
                                  stand_l, wall_s, haz):
            g = grids[rid]
            rows, cols = len(g), len(g[0])
            world_w = cols * TILE
            px, py = (c + 0.5) * TILE, (r + 0.5) * TILE
            start_tip_x = px + hdir * 28.0
            start_tip_y = py - 1.0
            stx, sty = int(start_tip_x // TILE), int(start_tip_y // TILE)
            if 0 <= sty < rows and 0 <= stx < cols and (b_rows[sty] & (1 << stx)):
                start_tip_x = px + hdir * 10.0

            def aabb_free(x: float, y: float) -> bool:
                if x - HALF_W < 1.0 or x + HALF_W > world_w - 1.0 or y - HALF_H < 1.0 or y + HALF_H > rows * TILE - 1.0:
                    return False
                c0 = int((x - HALF_W + 1.0) // TILE)
                c1 = int((x + HALF_W - 1.0) // TILE)
                r0 = int((y - HALF_H + 2.0) // TILE)
                r1 = int((y + HALF_H - 2.0) // TILE)
                m = 0
                for cc in range(c0, c1 + 1):
                    m |= (1 << cc)
                for rr in range(r0, r1 + 1):
                    if rr < 0 or rr >= rows:
                        return False
                    if b_rows[rr] & m:
                        return False
                return True

            tip_x, tip_y = start_tip_x, start_tip_y
            cur_x, cur_y = px, py
            dist_done = 0.0
            hit_kind = "air"

            for _ in range(16):
                max_step = min(2800.0 * DT, max(0.0, K_HARPOON_MAX_DIST - dist_done))
                if max_step <= 0.01:
                    hit_kind = "air"
                    break
                nx_p = cur_x + hdir * 55.0 * DT
                if aabb_free(nx_p, cur_y):
                    cur_x = nx_p

                seg_start_x = tip_x
                travel_limit = max_step
                hit_edge = False
                end_raw = seg_start_x + hdir * travel_limit
                if end_raw < 12.0 or end_raw > world_w - 12.0:
                    clamped_x = min(max(end_raw, 12.0), world_w - 12.0)
                    bd = abs(clamped_x - seg_start_x)
                    if bd < travel_limit:
                        travel_limit = bd
                        hit_edge = True

                seg_end_x = seg_start_x + hdir * travel_limit
                tc_min = int(min(seg_start_x, seg_end_x) // TILE)
                tc_max = int(max(seg_start_x, seg_end_x) // TILE)
                tr = int(tip_y // TILE)
                cols_order = range(tc_min, tc_max + 1) if hdir > 0 else range(tc_max, tc_min - 1, -1)
                found_kind = None
                best_d = travel_limit + 1.0
                for tc in cols_order:
                    ch = g[tr][tc] if (0 <= tr < rows and 0 <= tc < cols) else "#"
                    is_bud = (ch == "O")
                    if not is_bud:
                        if ch in ("/", "\\"):
                            hs = True
                        else:
                            hs = bool(0 <= tr < rows and 0 <= tc < cols and (b_rows[tr] & (1 << tc)))
                        if not hs:
                            continue
                    edge_x = (tc * TILE) if hdir > 0 else ((tc + 1) * TILE)
                    d_x = (edge_x - seg_start_x) * hdir
                    if d_x < -1.0:
                        d_x = 0.0
                    if 0.0 <= d_x <= travel_limit + 1.0 and d_x < best_d:
                        best_d = d_x
                        found_kind = "bud" if is_bud else "wall"

                if found_kind is not None:
                    tip_x = seg_start_x + hdir * min(best_d, travel_limit)
                    hit_kind = found_kind
                    break
                tip_x = seg_end_x
                dist_done += travel_limit
                if hit_edge:
                    hit_kind = "wall"
                    break
                if dist_done >= K_HARPOON_MAX_DIST - 0.5:
                    hit_kind = "air"
                    break

            zip_t = 0.0
            for _ in range(30):
                zip_t += DT
                dx, dy = tip_x - cur_x, tip_y - cur_y
                d_len = math.hypot(dx, dy)
                if d_len < 24.0 or zip_t >= 0.24:
                    break
                nx = cur_x + (dx / d_len) * 1480.0 * DT
                ny = cur_y + (dy / d_len) * 1480.0 * DT
                mx = nx if aabb_free(nx, cur_y) else cur_x
                my = ny if aabb_free(mx, ny) else cur_y
                moved_sq = (mx - cur_x) ** 2 + (my - cur_y) ** 2
                cur_x, cur_y = mx, my
                if moved_sq < 1.5:
                    if hit_kind != "bud":
                        hit_kind = "wall"
                    break

            cc0, rr0 = int(cur_x // TILE), int(cur_y // TILE)
            dc_sh, dr_sh = cc0 - c, rr0 - r
            grounds: set[tuple[int, int]] = set()
            walls: dict[tuple[int, int], int] = {}
            pset: set[tuple[int, int]] = set()

            if hit_kind == "bud":
                apply_macro_collect(lib["hz_bud_exit"][0 if hdir < 0 else 1], 1, dc_sh, dr_sh, b_rows, rows, cols,
                                    r, c, stand_l, wall_s, haz, grounds, walls, pset)
            elif hit_kind == "wall":
                apply_macro_collect(lib["hz_wall_exit"][0], base_dj, dc_sh, dr_sh, b_rows, rows, cols,
                                    r, c, stand_l, wall_s, haz, grounds, walls, pset)
                for tpl in lib["fall"]:
                    apply_macro_collect(tpl, base_dj, dc_sh, dr_sh, b_rows, rows, cols,
                                        r, c, stand_l, wall_s, haz, grounds, walls, pset)
            else:
                apply_macro_collect(lib["hz_air_exit"][0 if hdir < 0 else 1], base_dj, dc_sh, dr_sh, b_rows, rows, cols,
                                    r, c, stand_l, wall_s, haz, grounds, walls, pset)
            return grounds, walls, pset

        def compute_geo_moves(rid: str, c: int, r: int, res_mask: int):
            g = grids[rid]
            rows, cols = len(g), len(g[0])
            b_rows = body_solid_rows[rid]
            grounds: set[tuple[int, int]] = set()
            walls: dict[tuple[int, int], int] = {}
            pset: set[tuple[int, int]] = set()

            def stand_l(cc: int, rr: int) -> bool:
                if rr < 0 or rr >= rows or cc < 0 or cc >= cols:
                    return False
                if (b_rows[rr] & (1 << cc)) or g[rr][cc] in ("^", "v"):
                    return False
                if g[rr][cc] in ("/", "\\") or (cc, rr) in plat_stand.get(rid, ()):
                    return True
                if rr + 1 >= rows:
                    return False
                return (g[rr + 1][cc] in ("-", "/", "\\", "M")) or bool(b_rows[rr + 1] & (1 << cc))

            def wall_s(cc: int, rr: int) -> bool:
                if rr < 0 or rr >= rows or cc < 0 or cc >= cols:
                    return True
                ch = g[rr][cc]
                if ch in ("-", "/", "\\"):
                    return False
                return bool(b_rows[rr] & (1 << cc))

            def haz(cc: int, rr: int) -> bool:
                if rr < 0 or rr >= rows or cc < 0 or cc >= cols:
                    return False
                return g[rr][cc] in ("^", "v")

            is_grounded = stand_l(c, r)
            on_plat = (c, r) in plat_stand.get(rid, ())
            dj_avail = res_mask & 1

            if on_plat:
                for (cc2, rr2) in plat_stand[rid]:
                    grounds.add((cc2, rr2))

            if is_grounded or on_plat:
                for dc in (-1, 1):
                    nc = c + dc
                    if 0 <= nc < cols and not (b_rows[r] & (1 << nc)) and g[r][nc] not in ("^", "v"):
                        if stand_l(nc, r):
                            grounds.add((nc, r))
                    if g[r][c] in ("/", "\\") and 0 <= nc < cols:
                        for dr in (-1, 1):
                            nr = r + dr
                            if 0 <= nr < rows and not (b_rows[nr] & (1 << nc)) and g[nr][nc] not in ("^", "v") and stand_l(nc, nr):
                                grounds.add((nc, nr))

            if g[r][c] == "M":
                for tpl in lib["mushroom"]:
                    apply_macro_collect(tpl, 1, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)

            for (ux, uy, uw, uh) in updrafts.get(rid, []):
                if ux <= c < ux + uw and uy <= r < uy + uh:
                    top_r = uy - 1
                    for rr in range(r - 1, max(-1, top_r - 1), -1):
                        if rr < 0 or (b_rows[rr] & (1 << c)) or haz(c, rr):
                            break
                        if stand_l(c, rr):
                            grounds.add((c, rr))
                        elif wall_s(c - 1, rr) or wall_s(c + 1, rr):
                            walls[(c, rr)] = max(walls.get((c, rr), 0), 1 if has_dj else 0)
                    for s in (-1, 0, 1):
                        x = (c + 0.5) * TILE
                        y = (top_r + 0.5) * TILE
                        vx = s * phys_cfg["runSpeed"] * 0.7
                        vy = -360.0
                        for _ in range(60):
                            ga = gravity * (apex_mult if abs(vy) < apex_thr else 1.0)
                            vy = min(max_fall, vy + ga * DT)
                            nx, ny = x + vx * DT, y + vy * DT
                            ncc, nrr = int(nx // TILE), int(ny // TILE)
                            if not (0 <= ncc < cols and 0 <= nrr < rows) or (b_rows[nrr] & (1 << ncc)):
                                break
                            x, y = nx, ny
                            if stand_l(ncc, nrr):
                                grounds.add((ncc, nrr))
                            elif wall_s(ncc - 1, nrr) or wall_s(ncc + 1, nrr):
                                walls[(ncc, nrr)] = max(walls.get((ncc, nrr), 0), 1 if has_dj else 0)

            if is_grounded or on_plat:
                for gname in ("ground", "ground_dash", "ground_dj", "ground_dj_dash"):
                    for tpl in lib[gname]:
                        apply_macro_collect(tpl, 1, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                has_bud_below = any(
                    0 <= c + ddx < cols and 0 <= r + ddy < rows and g[r + ddy][c + ddx] == "O"
                    for ddy in (1, 2, 3) for ddx in (-1, 0, 1)
                )
                if has_bud_below:
                    for tpl in lib["pogo"]:
                        apply_macro_collect(tpl, 1, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                for tpl in lib["fall"]:
                    apply_macro_collect(tpl, 1, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                if r + 1 < rows and not (b_rows[r + 1] & (1 << c)) and not haz(c, r + 1) and stand_l(c, r + 1):
                    grounds.add((c, r + 1))
            else:
                lw = wall_s(c - 1, r)
                rw = wall_s(c + 1, r)
                if lw or rw:
                    for tpl_list_name in ("wall_kick", "wall_return", "wall_dj", "wall_dash", "wall_dj_dash"):
                        if tpl_list_name in ("wall_dj", "wall_dj_dash") and not dj_avail:
                            continue
                        lst = lib[tpl_list_name]
                        if lw and len(lst) >= 1:
                            apply_macro_collect(lst[0], dj_avail, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                        if rw and len(lst) >= 2:
                            apply_macro_collect(lst[1], dj_avail, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                for tpl in lib["fall"]:
                    apply_macro_collect(tpl, dj_avail, 0, 0, b_rows, rows, cols, r, c, stand_l, wall_s, haz, grounds, walls, pset)
                if r + 1 < rows and not (b_rows[r + 1] & (1 << c)) and not haz(c, r + 1) and stand_l(c, r + 1):
                    grounds.add((c, r + 1))

            if is_grounded or on_plat or wall_s(c - 1, r) or wall_s(c + 1, r):
                base_dj = 1 if is_grounded else dj_avail
                for hdir in (-1, 1):
                    hz_g, hz_w, hz_p = compute_harpoon_local(rid, c, r, base_dj, hdir, b_rows, stand_l, wall_s, haz)
                    grounds.update(hz_g)
                    for k_w, v_w in hz_w.items():
                        walls[k_w] = max(walls.get(k_w, 0), v_w)
                    pset.update(hz_p)

            return grounds, walls, pset

        bf_cache: dict[tuple[str, int, int], tuple] = {}
        bf_d_nodes: dict[str, list[tuple[int, int]]] = {
            rrid: [(cc, rr) for rr in range(len(gg)) for cc in range(len(gg[0])) if gg[rr][cc] == "D"]
            for rrid, gg in grids.items()
        }

        def bf_nodes_for_stance(rid: str, c: int, r: int):
            dlist = [pos for pos in bf_d_nodes.get(rid, []) if pos not in broken_tiles[rid]]
            if not dlist:
                return ()
            near_any = any(((dx - c) * TILE) ** 2 + ((dy - r) * TILE) ** 2 <= (K_BUTTERFLY_MAX_PX + 48.0) ** 2
                           for (dx, dy) in dlist)
            if not near_any:
                return ()
            ck = (rid, c, r)
            if ck in bf_cache:
                return bf_cache[ck]

            b_rows = body_solid_rows[rid]
            g = grids[rid]
            rows, cols = len(g), len(g[0])

            def bf_obs(tc: int, tr: int) -> bool:
                if tr < 0 or tr >= rows or tc < 0 or tc >= cols:
                    return True
                ch = g[tr][tc]
                if ch == "#":
                    return True
                if ch in ("B", "F") and (tc, tr) not in broken_tiles[rid]:
                    return True
                return (ch not in ("%", "-", "/", "\\", "O", "M", "D")) and bool(b_rows[tr] & (1 << tc))

            seeds = [(sc, sr) for (sc, sr) in ((c, r), (c, r - 1))
                     if 0 <= sc < cols and 0 <= sr < rows and not bf_obs(sc, sr)]
            visited_bf = set(seeds)
            qbf = deque(seeds)
            hackable: set[tuple[int, int]] = set()
            max_r2 = K_BUTTERFLY_MAX_PX * K_BUTTERFLY_MAX_PX
            while qbf:
                fc, fr = qbf.popleft()
                for dpos in dlist:
                    if abs(dpos[0] - fc) <= 1 and abs(dpos[1] - fr) <= 1:
                        hackable.add(dpos)
                for ddc, ddr in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nc2, nr2 = fc + ddc, fr + ddr
                    if (nc2, nr2) in visited_bf or bf_obs(nc2, nr2):
                        continue
                    if ((nc2 - c) * TILE) ** 2 + ((nr2 - r) * TILE) ** 2 > max_r2:
                        continue
                    visited_bf.add((nc2, nr2))
                    qbf.append((nc2, nr2))
            out = tuple(sorted(hackable))
            bf_cache[ck] = out
            return out

        def enqueue_ground(rid: str, c: int, r: int):
            if rid not in grids or c < 0 or r < 0 or r >= len(grids[rid]) or c >= len(grids[rid][0]):
                return
            if (body_solid_rows[rid][r] & (1 << c)) or grids[rid][r][c] in ("^", "v"):
                return
            pass_cells.add((rid, c, r))
            key = (rid, c, r, 1)
            if key not in visited_nodes:
                visited_nodes.add(key)
                q.append(key)

        def enqueue_wall(rid: str, c: int, r: int, dj_avail: int):
            if rid not in grids or c < 0 or r < 0 or r >= len(grids[rid]) or c >= len(grids[rid][0]):
                return
            if (body_solid_rows[rid][r] & (1 << c)) or grids[rid][r][c] in ("^", "v"):
                return
            pass_cells.add((rid, c, r))
            key = (rid, c, r, 1 if dj_avail else 0)
            if key not in visited_nodes:
                visited_nodes.add(key)
                q.append(key)

        q: deque = deque()
        if not visited_nodes:
            sr, sc, srr = start_pos
            enqueue_ground(sr, sc, srr)
        else:
            q.extend(list(visited_nodes))

        while q:
            rid, c, r, res_mask = q.popleft()
            visited_rooms.add(rid)
            pass_cells.add((rid, c, r))
            g = grids[rid]
            rows, cols = len(g), len(g[0])

            if has_slam:
                for dr in (-1, 0, 1):
                    for dc in (-1, 0, 1):
                        nc, nr = c + dc, r + dr
                        if 0 <= nr < rows and 0 <= nc < cols and g[nr][nc] in ("B", "F") and (nc, nr) not in broken_tiles[rid]:
                            gid = topologies[rid]["group_ids"][nr][nc]
                            if gid > 0 and gid not in broken_groups[rid]:
                                broken_groups[rid].add(gid)
                                for (gc, gr) in topologies[rid]["groups"].get(gid, []):
                                    broken_tiles[rid].add((gc, gr))
                                broken_any_new = True

            for (lc, lr, lflag) in topologies[rid]["levers"]:
                if lflag not in sim_flags and abs(lc - c) <= 2 and abs(lr - r) <= 1:
                    sim_flags.add(lflag)
                    broken_any_new = True

            for (ax, ay, aw, ah, cflag) in arenas.get(rid, []):
                if cflag not in sim_flags:
                    px, py = (c + 0.5) * TILE, (r + 0.5) * TILE
                    if (ax * TILE + 22.0 <= px <= (ax + aw) * TILE - 22.0 and
                            ay * TILE + 8.0 <= py <= (ay + ah) * TILE - 8.0):
                        sim_flags.add(cflag)
                        broken_any_new = True

            hack_d_list = bf_nodes_for_stance(rid, c, r)
            hacked_now = False
            for (nc, nr) in hack_d_list:
                if (nc, nr) in broken_tiles[rid]:
                    continue
                # Marking D itself Empty changes no movement passability ('D' SpiritNode is non-solid for both
                # hero & butterfly); a new fixpoint pass is only needed if a linked B/F wall group actually breaks.
                broken_tiles[rid].add((nc, nr))
                hacked_now = True
                for gid in topologies[rid]["node_links"].get((nc, nr), []):
                    if gid > 0 and gid not in broken_groups[rid]:
                        broken_groups[rid].add(gid)
                        broken_any_new = True
                        for (gc, gr) in topologies[rid]["groups"].get(gid, []):
                            broken_tiles[rid].add((gc, gr))
            if hacked_now:
                bf_cache.clear()

            # If any wall group or gate-affecting flag changed during this pass, our body_solid_rows snapshot is stale.
            # Stop this pass immediately and restart on a clean rebuilt snapshot (prevents stale-geometry cache writes).
            if broken_any_new:
                break

            b_rows = body_solid_rows[rid]
            for ex in rooms[rid]["exits"]:
                d = ex["dir"]
                px = (c + 0.5) * TILE
                py = (r + 0.5) * TILE
                coord = py if d in ("left", "right") else px
                locked = any(lk["dir"] == d and lk["min_coord"] <= coord <= lk["max_coord"] and lk["flag"] not in sim_flags
                             for lk in rooms[rid].get("locks", []))
                if locked:
                    continue

                triggered = False
                if d == "left" and c <= 1 and ex["min_coord"] <= py <= ex["max_coord"] and not (b_rows[r] & 1):
                    triggered = True
                elif d == "right" and c >= cols - 2 and ex["min_coord"] <= py <= ex["max_coord"] and not (b_rows[r] & (1 << (cols - 1))):
                    triggered = True
                elif d == "top" and r <= 2 and ex["min_coord"] <= px <= ex["max_coord"] and not (b_rows[0] & (1 << c)):
                    triggered = True
                elif d == "bottom" and r >= rows - 2 and ex["min_coord"] <= px <= ex["max_coord"] and not (b_rows[rows - 1] & (1 << c)):
                    triggered = True

                if triggered and ex["target"] in grids:
                    trid = ex["target"]
                    reached_exits.add((rid, trid))
                    tg = grids[trid]
                    trows, tcols = len(tg), len(tg[0])
                    tb = body_solid_rows[trid]
                    td = ex["target_dir"]
                    tmin, tmax = 0.0, 99999.0
                    for rev in rooms[trid]["exits"]:
                        if rev["dir"] == td and rev["target"] == rid:
                            tmin, tmax = rev["min_coord"], rev["max_coord"]
                            break
                    if td in ("left", "right"):
                        ec = 0 if td == "left" else tcols - 1
                        ic = 1 if td == "left" else tcols - 2
                        for rr in range(1, trows - 1):
                            ry = (rr + 0.5) * TILE
                            if tmin <= ry <= tmax and not (tb[rr] & (1 << ec)) and not (tb[rr] & (1 << ic)):
                                if rr_entry_ok(tg, tb, ic, rr):
                                    enqueue_ground(trid, ic, rr)
                                else:
                                    enqueue_wall(trid, ic, rr, 1 if has_dj else 0)
                    elif td == "top":
                        for cc in range(1, tcols - 1):
                            cx = (cc + 0.5) * TILE
                            if tmin <= cx <= tmax and not (tb[0] & (1 << cc)) and not (tb[1] & (1 << cc)):
                                if rr_entry_ok(tg, tb, cc, 1):
                                    enqueue_ground(trid, cc, 1)
                                else:
                                    enqueue_wall(trid, cc, 1, 1 if has_dj else 0)
                    elif td == "bottom":
                        for cc in range(1, tcols - 1):
                            cx = (cc + 0.5) * TILE
                            rr_e = max(1, trows - 3)
                            if tmin <= cx <= tmax and not (tb[trows - 1] & (1 << cc)) and not (tb[trows - 2] & (1 << cc)):
                                if rr_entry_ok(tg, tb, cc, rr_e):
                                    enqueue_ground(trid, cc, rr_e)
                                else:
                                    enqueue_wall(trid, cc, rr_e, 1 if has_dj else 0)

            cache_key = (rid, pass_geo_ver[rid])
            rcache = geo_cache.get(cache_key)
            if rcache is None:
                rcache = {}
                geo_cache[cache_key] = rcache
            node_key = (c, r, res_mask)
            cached = rcache.get(node_key)
            if cached is None:
                grounds, walls, pset = compute_geo_moves(rid, c, r, res_mask)
                cached = (grounds, tuple((wc, wr, wd) for (wc, wr), wd in walls.items()), frozenset(pset))
                rcache[node_key] = cached

            grounds, walls_l, pset = cached
            for (gc, gr) in grounds:
                enqueue_ground(rid, gc, gr)
            for (wc, wr, wd) in walls_l:
                enqueue_wall(rid, wc, wr, wd)
            for (pc, pr) in pset:
                pass_cells.add((rid, pc, pr))

        pass_cells_by_room: dict[str, set[tuple[int, int]]] = {}
        for (rrid, cc, rr) in pass_cells:
            pass_cells_by_room.setdefault(rrid, set()).add((cc, rr))

        for rid in visited_rooms:
            if rid not in grids:
                continue
            g = grids[rid]
            pcr = pass_cells_by_room.get(rid, set())
            for (cc, rr) in pcr:
                ch = g[rr][cc]
                if ch in ("1", "2", "3", "H", "G", "J", "K", "Y"):
                    reached_items.add((rid, ch, cc, rr))
            for rr in range(len(g)):
                for cc in range(len(g[0])):
                    if g[rr][cc] in ("X", "V", "R"):
                        if any(abs(pc - cc) <= 8 and abs(pr - rr) <= 6 for (pc, pr) in pcr):
                            reached_items.add((rid, g[rr][cc], cc, rr))

        if not broken_any_new:
            break

    return visited_rooms, reached_items, reached_exits, broken_tiles


def rr_entry_ok(g: list[str], b_rows: list[int], c: int, r: int) -> bool:
    if r < 0 or r >= len(g) or c < 0 or c >= len(g[0]):
        return False
    if (b_rows[r] & (1 << c)) or g[r][c] in ("^", "v"):
        return False
    if g[r][c] in ("/", "\\"):
        return True
    if r + 1 >= len(g):
        return False
    return (g[r + 1][c] in ("-", "/", "\\", "M")) or bool(b_rows[r + 1] & (1 << c))
