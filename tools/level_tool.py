#!/usr/bin/env python3
"""
Glimmerdeep (萤渊) Level Validator, Dual-Scale Physics Reachability BFS Tester & Map Visualizer.

Synced 1:1 with C++:
  - Breakable groups: 4-neighbor same-char ('B'/'F') groups, atomic group break; explicit @LINK vs default nodeLinks.
  - Spirit Butterfly hacking: collision-aware flight simulation (kButterflySolid blocks '#', unbroken 'B'/'F', closed
    gates; passes SpiritVent '%' and OneWay '-'), max distance 760px from body, must fly to +/-1 tile of 'D' to hack.
  - World.txt 'LOCK' coord-range flags and PlayerData world flags, one-shot latching @LEVER and '@GATE' positions.
  - Dual-scale action-chain physics simulation (tools/physics_reach.py):
      * baseline  (code default PhysicsConfig parsed from math_types.h: runSpeed=295, jumpVel=635, dashSpeed=780)
      * handheld  (save_manager CFG_V2 handheld preset: runSpeed=400, jumpVel=700, gravity=1650, dashSpeed=900)
      * Macros: ground jump, air dash (has_dash), double jump (has_dj), wall jump & chimney (initial), PogoBud pogo,
        BounceMushroom bounce, and exact Clawline needle (hover 55, max 248, zip 1480/0.24s, bud/wall/air exits).

Gate policy (physics-faithful; never blocks on real initial abilities):
  - Initial wall jump allows REAL single-wall climbing (C++ formula verified: kick vy=600/vx=278, lock 0.082s, return at
    t=0.417s with net gain +108.3px per kick), and Clawline is also unlocked from start. Old level_tool forbade single-wall
    climb & needle, hiding real sequence breaks.
  - --strict-gates HARD-checks on BOTH presets (baseline & handheld): zero softlocks ('1' in S0, '2' in S1, '3' in S2) and
    Stage-4 100% room & item reachability.
  - Ability-order skips (2 in S0, 3 in S1, Boss X in S2) are reported transparently as SEQUENCE-BREAK NOTE by default and
    become hard errors ONLY with explicit --strict-order (for authors choosing to wall off speedrun skips).

Usage:
    python tools/level_tool.py --strict-gates                     # dual-scale strict audit (default)
    python tools/level_tool.py --strict-gates --phys baseline     # baseline physics only (faster)
    python tools/level_tool.py --strict-gates --strict-handheld-gates
"""

from __future__ import annotations
import argparse
import math
import sys
from collections import deque
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from physics_reach import simulate_world_reach, get_physics_preset  # noqa: E402

LEVELS_DIR = Path(__file__).resolve().parent.parent / "app" / "src" / "main" / "assets" / "levels"
TILE_PX = 32
SCREEN_W_TILES = 960.0 / 32.0   # 30.0
SCREEN_H_TILES = 540.0 / 32.0   # 16.875

TILE_COLORS = {
    "#": (24, 52, 74),
    "-": (56, 145, 165),
    "/": (40, 118, 142),
    "\\": (40, 118, 142),
    "^": (220, 64, 158),
    "v": (220, 64, 158),
    "B": (80, 245, 230),
    "F": (255, 204, 72),
    "M": (185, 86, 245),
    "O": (105, 250, 255),
    "S": (70, 255, 215),
    "P": (240, 255, 250),
    "1": (64, 255, 235),
    "2": (140, 215, 255),
    "3": (255, 210, 88),
    "H": (90, 255, 195),
    "G": (255, 222, 95),
    "J": (125, 255, 210),
    "K": (130, 195, 255),
    "Y": (255, 215, 110),
    "T": (245, 195, 110),
    "L": (110, 235, 255),
    "%": (60, 195, 215),
    "D": (95, 255, 250),
    "c": (75, 210, 145),
    "m": (205, 120, 255),
    "t": (145, 78, 210),
    "k": (96, 220, 255),
    "e": (255, 92, 130),
    "X": (255, 50, 95),
    "V": (250, 95, 175),
    "R": (255, 224, 92),
}

DIR_TO_ID = {"left": 0, "right": 1, "top": 2, "bottom": 3}


def parse_world(world_file: Path):
    rooms = {}
    cur = None
    for raw in world_file.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if parts[0] == "ROOM":
            rid = parts[1]
            rooms[rid] = {
                "id": rid,
                "file": parts[2],
                "biome": parts[3],
                "map": tuple(int(x) for x in parts[4:8]),
                "name": " ".join(parts[8:]),
                "exits": [],
                "locks": [],
            }
            cur = rooms[rid]
        elif parts[0] == "EXIT" and cur is not None:
            min_c = float(parts[4]) if len(parts) >= 6 else 0.0
            max_c = float(parts[5]) if len(parts) >= 6 else 99999.0
            cur["exits"].append({
                "dir": parts[1],
                "target": parts[2],
                "target_dir": parts[3],
                "min_coord": min_c,
                "max_coord": max_c,
            })
        elif parts[0] == "LOCK" and cur is not None:
            # C++ level.cpp: ls >> dirStr >> flag; optional [cr cg cb] (default 1.0 0.25 0.45);
            # then optional [minCoord maxCoord] (default 0.0 .. 99999.0). Units: world pixels.
            min_c, max_c = 0.0, 99999.0
            idx = 3
            if len(parts) >= 6:
                try:
                    float(parts[3]); float(parts[4]); float(parts[5])
                    idx = 6
                except ValueError:
                    idx = 3
            if len(parts) >= idx + 2:
                try:
                    min_c, max_c = float(parts[idx]), float(parts[idx + 1])
                except ValueError:
                    min_c, max_c = 0.0, 99999.0
            cur["locks"].append({
                "dir": parts[1],
                "flag": parts[2],
                "min_coord": min_c,
                "max_coord": max_c,
            })
    return rooms


def load_room_file(path: Path) -> tuple[list[str], list[tuple[int, str]]]:
    grid = []
    directives = []
    for line_no, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        if not raw or raw.startswith("//"):
            continue
        if raw.startswith("@"):
            directives.append((line_no, raw.strip()))
            continue
        grid.append(raw)
    return grid, directives


def load_grid(path: Path) -> list[str]:
    grid, _ = load_room_file(path)
    return grid


KNOWN_DIRECTIVES = {
    "@PLAT": (8, 9),        # @PLAT x1 y1 x2 y2 w h speed [oneway]
    "@CRUMBLE": (4, 4),     # @CRUMBLE tx ty w
    "@GATE": (8, 8),        # @GATE tx ty w h openDx openDy flag
    "@UPDRAFT": (5, 6),     # @UPDRAFT tx ty w h [strength]
    "@CONVEYOR": (6, 6),    # @CONVEYOR tx ty w h vx
    "@WATER": (5, 5),       # @WATER tx ty w h
    "@ICE": (5, 5),         # @ICE tx ty w h
    "@LINK": (5, 5),        # @LINK nodeCol nodeRow wallCol wallRow
    "@LEVER": (4, 4),       # @LEVER tx ty flag
    "@CAM_LOCK": (5, 5),    # @CAM_LOCK tx ty w h
    "@HAZARD_SAFE": (3, 3), # @HAZARD_SAFE tx ty
    "@ARENA": (7, 99),      # @ARENA tx ty w h clearFlag wave1 [wave2...]
    "@BOSS": (4, 4),        # @BOSS idOrKind tx ty
}

CONTENT_REGISTRY_CPP = Path(__file__).resolve().parent.parent / "app" / "src" / "main" / "cpp" / "game" / "data" / "content_registry.cpp"


def load_registered_enemy_chars() -> tuple[list[str], list[str]]:
    """Parse EnemySpec rows from content_registry.cpp -> (all_map_chars, arena_wave_chars).

    Matches C++ level.cpp & combat_pipeline.cpp rules: an enemy char is valid in @ARENA waves iff
    its EnemySpec has indestructible == false. Re-parsed automatically whenever kEnemySpecs changes.
    """
    import re as _re
    all_chars: list[str] = []
    arena_chars: list[str] = []
    if CONTENT_REGISTRY_CPP.exists():
        src = CONTENT_REGISTRY_CPP.read_text(encoding="utf-8")
        pat = _re.compile(
            r"EnemySpec\{\s*EnemyType::\w+\s*,\s*'([^'])'\s*,"
            r"\s*[-\d.]+f\s*,\s*[-\d.]+f\s*,\s*[-\d.]+f\s*,\s*\d+\s*,\s*\d+\s*,"
            r"\s*(?:true|false)\s*,\s*(true|false)"
        )
        for m in pat.finditer(src):
            mc, indestruct = m.group(1), m.group(2)
            if mc not in all_chars:
                all_chars.append(mc)
            if indestruct == "false" and mc not in arena_chars:
                arena_chars.append(mc)
    if not arena_chars:
        arena_chars = list("cmtke")
    return all_chars, arena_chars


ALL_REGISTERED_ENEMY_CHARS, VALID_ENEMY_WAVE_CHARS_LIST = load_registered_enemy_chars()
VALID_ENEMY_WAVE_CHARS = set(VALID_ENEMY_WAVE_CHARS_LIST)


KNOWN_BOSS_DIRECTIVE_IDS = {"blighthorn", "vespera", "solaria", "1", "2", "3"}
GLOBAL_WORLD_FLAGS = {"boss1_defeated", "boss2_defeated", "boss3_defeated", "has_dash", "has_doublejump", "has_slam"}


def validate_directives(rid: str, cols: int, rows: int, directives: list[tuple[int, str]],
                        grid: list[str] | None = None,
                        warnings: list[str] | None = None) -> tuple[list[str], int]:
    """
    Static validation of directives (syntax, bounds, cross-reference sanity).
    NOTE: Dynamic physics of directives is NOT simulated here (see simulate_world_bfs for what BFS models).
    """
    errs = []
    boss_directives = 0
    lever_flags: set[str] = set()
    arena_flags: set[str] = set()
    gate_refs: list[tuple[int, str, str]] = []

    for line_no, dline in directives:
        toks = dline.split()
        cmd = toks[0]
        if cmd not in KNOWN_DIRECTIVES:
            errs.append(f"Room {rid}:{line_no} unknown directive '{cmd}'")
            continue
        lo, hi = KNOWN_DIRECTIVES[cmd]
        if not (lo <= len(toks) <= hi):
            errs.append(f"Room {rid}:{line_no} directive {cmd} expects {lo}..{hi} tokens, got {len(toks)}")
            continue
        try:
            if cmd == "@PLAT":
                nums = [float(x) for x in toks[1:8]]
                if nums[4] <= 0 or nums[5] <= 0 or nums[6] <= 0:
                    errs.append(f"Room {rid}:{line_no} @PLAT requires positive w/h/speed")
            elif cmd == "@CRUMBLE":
                tx, ty, w = float(toks[1]), float(toks[2]), float(toks[3])
                if not (0 <= tx < cols and 0 <= ty < rows and w > 0):
                    errs.append(f"Room {rid}:{line_no} @CRUMBLE out of bounds")
            elif cmd == "@GATE":
                tx, ty, w, h, _dx, _dy = [float(x) for x in toks[1:7]]
                if not (0 <= tx < cols and 0 <= ty < rows and w > 0 and h > 0):
                    errs.append(f"Room {rid}:{line_no} @GATE out of bounds")
                gate_refs.append((line_no, toks[7], dline))
            elif cmd in ("@UPDRAFT", "@CONVEYOR", "@WATER", "@ICE", "@CAM_LOCK"):
                tx, ty, w, h = [float(x) for x in toks[1:5]]
                if len(toks) >= 6:
                    float(toks[5])
                if not (0 <= tx < cols and 0 <= ty < rows and w > 0 and h > 0):
                    errs.append(f"Room {rid}:{line_no} {cmd} out of bounds")
            elif cmd == "@LINK":
                nc, nr, wc, wr = [int(x) for x in toks[1:5]]
                if not (0 <= nc < cols and 0 <= nr < rows and 0 <= wc < cols and 0 <= wr < rows):
                    errs.append(f"Room {rid}:{line_no} @LINK coordinates out of grid bounds")
                elif grid is not None:
                    # C++ level.cpp:609-613 silently drops @LINK when target group id == 0 (non-breakable tile),
                    # and the D fallback box then kicks in. Catch that silently-broken author intent here.
                    tch = grid[wr][wc] if wc < len(grid[wr]) else "."
                    nch = grid[nr][nc] if nc < len(grid[nr]) else "."
                    if tch not in ("B", "F"):
                        errs.append(f"Room {rid}:{line_no} @LINK target ({wc},{wr}) is '{tch}', not breakable 'B'/'F' — C++ gid=0 drops the link!")
                    if nch != "D":
                        errs.append(f"Room {rid}:{line_no} @LINK node ({nc},{nr}) is '{nch}', not SpiritNode 'D' — no node exists there to trigger this link!")
            elif cmd == "@LEVER":
                tx, ty = float(toks[1]), float(toks[2])
                if not (0 <= tx < cols and 0 <= ty < rows):
                    errs.append(f"Room {rid}:{line_no} @LEVER out of bounds")
                lever_flags.add(toks[3])
            elif cmd == "@HAZARD_SAFE":
                tx, ty = float(toks[1]), float(toks[2])
                if not (0 <= tx < cols and 0 <= ty < rows):
                    errs.append(f"Room {rid}:{line_no} @HAZARD_SAFE out of bounds")
            elif cmd == "@ARENA":
                tx, ty, w, h = [float(x) for x in toks[1:5]]
                if not (0 <= tx < cols and 0 <= ty < rows and w > 0 and h > 0):
                    errs.append(f"Room {rid}:{line_no} @ARENA bounds out of grid")
                arena_flags.add(toks[5])
                for wtok in toks[6:]:
                    bad = [c for c in wtok if c not in VALID_ENEMY_WAVE_CHARS]
                    if bad:
                        errs.append(f"Room {rid}:{line_no} @ARENA wave '{wtok}' has unknown enemy char(s): {bad}")
            elif cmd == "@BOSS":
                if toks[1] not in KNOWN_BOSS_DIRECTIVE_IDS:
                    errs.append(f"Room {rid}:{line_no} @BOSS id '{toks[1]}' unknown (use blighthorn/vespera/solaria or 1/2/3) — C++ would silently spawn NO boss!")
                tx, ty = float(toks[2]), float(toks[3])
                if not (0 <= tx < cols and 0 <= ty < rows):
                    errs.append(f"Room {rid}:{line_no} @BOSS out of bounds")
                boss_directives += 1
        except ValueError:
            errs.append(f"Room {rid}:{line_no} malformed numeric parameter in '{dline}'")

    if warnings is not None:
        known_flags = lever_flags | arena_flags | GLOBAL_WORLD_FLAGS
        for line_no, gflag, dline in gate_refs:
            if gflag not in known_flags:
                warnings.append(f"Room {rid}:{line_no} @GATE flag '{gflag}' is not produced by any @LEVER/@ARENA in this room or global flags (verify another room/quest sets it): {dline}")
        if lever_flags & arena_flags:
            warnings.append(f"Room {rid} shares flag name(s) {sorted(lever_flags & arena_flags)} between @LEVER and @ARENA clearFlag — intended?")
    return errs, boss_directives


def build_room_topology(grid: list[str], directives: list[tuple[int, str]]) -> dict:
    """
    Exact Python mirror of C++ loadRoom topology (level.cpp:499-700):
      - Same-type ('B' with 'B', 'F' with 'F') 4-neighbor orthogonal groups on the pristine ASCII grid.
      - nodeLinks: explicit @LINK pairs for nodes in explicitLinkedNodes; otherwise default room-local
        +/-15 col x +/-8 row scan of BreakableWall groups for every unlinked SpiritNode ('D').
    Also extracts @LEVER and @GATE metadata for static flag-based BFS reachability.
    """
    rows = len(grid)
    cols = max((len(r) for r in grid), default=0)
    group_ids = [[0] * cols for _ in range(rows)]
    groups: dict[int, list[tuple[int, int]]] = {}
    next_gid = 1

    for r in range(rows):
        for c in range(cols):
            ch = grid[r][c] if c < len(grid[r]) else "."
            if ch not in ("B", "F") or group_ids[r][c] != 0:
                continue
            gid = next_gid
            next_gid += 1
            cells: list[tuple[int, int]] = []
            st = [(c, r)]
            while st:
                x, y = st.pop()
                if x < 0 or y < 0 or x >= cols or y >= rows:
                    continue
                if group_ids[y][x] != 0:
                    continue
                cch = grid[y][x] if x < len(grid[y]) else "."
                if cch != ch:
                    continue
                group_ids[y][x] = gid
                cells.append((x, y))
                st.extend([(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)])
            groups[gid] = cells

    explicit_links: dict[tuple[int, int], list[int]] = {}
    explicit_nodes: set[tuple[int, int]] = set()
    levers: list[tuple[int, int, str]] = []
    gates: list[tuple[float, float, float, float, float, float, str]] = []

    for _line_no, dline in directives:
        toks = dline.split()
        if not toks:
            continue
        cmd = toks[0]
        try:
            if cmd == "@LINK" and len(toks) >= 5:
                nc, nr, wc, wr = int(toks[1]), int(toks[2]), int(toks[3]), int(toks[4])
                if 0 <= wc < cols and 0 <= wr < rows:
                    gid = group_ids[wr][wc]
                    if gid > 0:
                        explicit_links.setdefault((nc, nr), []).append(gid)
                        explicit_nodes.add((nc, nr))
            elif cmd == "@LEVER" and len(toks) >= 4:
                levers.append((int(float(toks[1])), int(float(toks[2])), toks[3]))
            elif cmd == "@GATE" and len(toks) >= 8:
                tx, ty, w, h, odx, ody = (float(toks[1]), float(toks[2]), float(toks[3]),
                                          float(toks[4]), float(toks[5]), float(toks[6]))
                gates.append((tx, ty, w, h, odx, ody, toks[7]))
        except ValueError:
            continue

    node_links: dict[tuple[int, int], list[int]] = {k: list(v) for k, v in explicit_links.items()}
    for r in range(rows):
        for c in range(cols):
            ch = grid[r][c] if c < len(grid[r]) else "."
            if ch != "D" or (c, r) in explicit_nodes:
                continue
            linked: list[int] = []
            for rr in range(max(0, r - 8), min(rows, r + 9)):
                for cc in range(max(0, c - 15), min(cols, c + 16)):
                    if grid[rr][cc] != "B":
                        continue
                    gid = group_ids[rr][cc]
                    if gid > 0 and gid not in linked:
                        linked.append(gid)
            node_links.setdefault((c, r), []).extend(linked)

    return {
        "cols": cols,
        "rows": rows,
        "group_ids": group_ids,
        "groups": groups,
        "node_links": node_links,
        "levers": levers,
        "gates": gates,
    }


def is_solid_tile(ch: str, broken_b: bool, broken_f: bool) -> bool:
    if ch == "#" or ch == "%":
        return True
    if ch == "B" and not broken_b:
        return True
    if ch == "F" and not broken_f:
        return True
    return False


def simulate_world_bfs(rooms: dict, grids: dict[str, list[str]],
                       has_dash: bool, has_dj: bool, has_slam: bool,
                       boss1_dead: bool, boss2_dead: bool,
                       directives_map: dict[str, list[tuple[int, str]]] | None = None,
                       extra_flags: set[str] | None = None,
                       phys_preset: str = "baseline"):
    """Dual-scale action-chain physics reachability (delegates to physics_reach.simulate_world_reach).

    phys_preset: 'baseline' (default code PhysicsConfig 295/635/780) or 'handheld' (CFG_V2 400/700/1650/900).
    Returns (visited_rooms, reached_items, reached_exits, broken_tiles) matching legacy call signature.
    """
    return simulate_world_reach(
        rooms, grids, has_dash, has_dj, has_slam, boss1_dead, boss2_dead,
        directives_map=directives_map, extra_flags=extra_flags,
        phys_cfg=get_physics_preset(phys_preset), build_topology_fn=build_room_topology,
        levels_dir=LEVELS_DIR)


def validate_world(rooms: dict, strict_gates: bool, phys_mode: str = "dual",
                   strict_order: bool = False) -> list[str]:
    errors = []
    warnings = []
    grids: dict[str, list[str]] = {}
    directives_map: dict[str, list[tuple[int, str]]] = {}
    abilities = set()
    shrines = shards = hp_vessels = marrows = skill_crystals = jade_chests = bosses = total_directives = 0
    story_tiles = 0

    print(f"{'Room':<8} {'Size':<8} {'Scr':<6} {'Biome':<8} {'Exits':<28} {'Items/Entities'}")
    print("-" * 96)

    for rid, meta in rooms.items():
        path = LEVELS_DIR / meta["file"]
        if not path.exists():
            errors.append(f"Missing room file: {path}")
            continue
        grid, directives = load_room_file(path)
        if not grid:
            errors.append(f"Empty room grid: {rid}")
            continue
        grids[rid] = grid
        directives_map[rid] = directives

        widths = {len(r) for r in grid}
        if len(widths) > 1:
            errors.append(f"Room {rid} has inconsistent row lengths: {sorted(widths)}")
        cols, rows = max(widths), len(grid)
        d_errs, d_bosses = validate_directives(rid, cols, rows, directives, grid=grid, warnings=warnings)
        errors.extend(d_errs)
        total_directives += len(directives)
        scr = (cols * rows) / (SCREEN_W_TILES * SCREEN_H_TILES)
        if rid != "r_cliff":
            story_tiles += cols * rows

        # 1. STRICT SPACE CHECK: zero spaces allowed in any room row!
        for r_idx, row in enumerate(grid):
            if " " in row:
                errors.append(f"Room {rid} row {r_idx} contains illegal space character(s) — use '.' or '#'!")

        counts: dict[str, int] = {}
        for row in grid:
            for ch in row:
                if ch != ".":
                    counts[ch] = counts.get(ch, 0) + 1

        if rid != "r_cliff":
            for ab in ("1", "2", "3"):
                if ab in counts:
                    abilities.add(ab)
            shrines += counts.get("S", 0)
            shards += counts.get("G", 0)
            hp_vessels += counts.get("H", 0)
            marrows += counts.get("J", 0)
            skill_crystals += counts.get("K", 0)
            jade_chests += counts.get("Y", 0)
            bosses += counts.get("X", 0) + counts.get("V", 0) + counts.get("R", 0) + d_bosses

        # 2. Verify exit openings INSIDE [minCoord, maxCoord] AND bidirectional symmetry!
        for ex in meta["exits"]:
            tgt = ex["target"]
            if tgt not in rooms:
                errors.append(f"Room {rid} exit points to unknown room: {tgt}")
                continue
            d = ex["dir"]
            td = ex["target_dir"]
            rev_exists = any(r_ex["dir"] == td and r_ex["target"] == rid for r_ex in rooms[tgt]["exits"])
            if not rev_exists:
                errors.append(f"Asymmetric exit: {rid} ({d}) -> {tgt} ({td}), but {tgt} has no {td} exit back to {rid}!")

            min_c, max_c = ex["min_coord"], ex["max_coord"]
            if d in ("left", "right"):
                col_i = 0 if d == "left" else cols - 1
                open_rows = [
                    r_i for r_i in range(rows)
                    if grid[r_i][col_i] == "." and min_c <= (r_i + 0.5) * TILE_PX <= max_c
                ]
                if len(open_rows) < 2:
                    errors.append(f"Room {rid} {d.upper()} exit to {tgt} has <2 open tiles in [{min_c},{max_c}]!")
            else:
                row_i = 0 if d == "top" else rows - 1
                open_cols = [
                    c_i for c_i in range(cols)
                    if grid[row_i][c_i] == "." and min_c <= (c_i + 0.5) * TILE_PX <= max_c
                ]
                if len(open_cols) < 2:
                    errors.append(f"Room {rid} {d.upper()} exit to {tgt} has <2 open tiles in [{min_c},{max_c}]!")

        exits_str = ", ".join(f"{e['dir'][0].upper()}->{e['target']}" for e in meta["exits"])
        notable_keys = set("123HGJKY%DTSLOXVRBFMO") | set(ALL_REGISTERED_ENEMY_CHARS)
        notable = ", ".join(f"{k}:{v}" for k, v in counts.items() if k in notable_keys)
        print(f"{rid:<8} {cols:>2}x{rows:<2}   {scr:>4.1f}   {meta['biome']:<8} {exits_str:<28} {notable}")

    total_screens = story_tiles / (SCREEN_W_TILES * SCREEN_H_TILES)
    story_rooms = [r for r in rooms if r != "r_cliff"]
    print("-" * 96)
    print(f"Story World: {len(story_rooms)} rooms | Area={total_screens:.1f} screens^2 | Abilities={sorted(abilities)} | "
          f"Shrines={shrines} | H={hp_vessels} G={shards} J={marrows} K={skill_crystals} Y(Jades)={jade_chests} | "
          f"Bosses={bosses} | Directives={total_directives}")

    # Registry sanity: duplicate mapChar across EnemySpec rows breaks level char lookup
    if CONTENT_REGISTRY_CPP.exists():
        import re as _re
        _src = CONTENT_REGISTRY_CPP.read_text(encoding="utf-8")
        _mcs = _re.findall(r"EnemySpec\{\s*EnemyType::\w+\s*,\s*'([^']+)'", _src)
        _seen, _dups = set(), set()
        for mc in _mcs:
            if mc in _seen:
                _dups.add(mc)
            _seen.add(mc)
        for dmc in sorted(_dups):
            errors.append(f"Duplicate EnemySpec mapChar '{dmc}' in content_registry.cpp (two enemy types share a level char)")

    if abilities != {"1", "2", "3"}:
        errors.append(f"Expected all 3 ability altars (1,2,3), found {sorted(abilities)}")
    if bosses < 3:
        errors.append(f"Expected at least the 3 core Bosses (X, V, R), found {bosses}")
    elif bosses > 3:
        print(f"NOTE: {bosses} total bosses registered (expanded roster >3 supported; ensure each is reachable).")

    # Minimap overlap check (story rooms only)
    occupied = {}
    for rid in story_rooms:
        mx, my, mw, mh = rooms[rid]["map"]
        for dy in range(mh):
            for dx in range(mw):
                cell = (mx + dx, my + dy)
                if cell in occupied:
                    errors.append(f"Minimap overlap at {cell}: {occupied[cell]} and {rid}")
                occupied[cell] = rid

    # 3. Dual-Scale Physics Reachability BFS Audit!
    if "r1" in grids:
        print("\n=== DUAL-SCALE PHYSICS REACHABILITY & GATE AUDIT ===")
        print("  Physics synced: default math_types.h PhysicsConfig (baseline) vs CFG_V2 handheld (400/700/1650/900).")
        print("  Macros: jump / double-jump / air-dash / wall-jump / PogoBud / mushroom / Clawline 248px needle & zip.")
        print("  Butterfly: real kButterflySolid flight (no hacking through solid '#'/unbroken 'B' walls), 760px link, nodeLinks.")
        print("  Approximations: spike/enemy pogo excluded as required bridges; @ARENA assumed winnable once entered.")

        stages = [
            ("Stage 0 (0 Abilities)", False, False, False, False, False),
            ("Stage 1 (+AirDash)",    True,  False, False, False, False),
            ("Stage 2 (+Dash+DblJmp)",True,  True,  False, False, False),
            ("Stage 3 (+All 3 + Boss1)", True, True, True, True, False),
            ("Stage 4 (Full Endgame)",True,  True,  True,  True,  True),
        ]

        presets_to_run: list[str] = []
        if phys_mode in ("dual", "baseline"):
            presets_to_run.append("baseline")
        if phys_mode in ("dual", "handheld"):
            presets_to_run.append("handheld")

        for preset in presets_to_run:
            cfg = get_physics_preset(preset)
            tag = (f"[裸装基线 run={cfg['runSpeed']:.0f} jump={cfg['jumpVel']:.0f} dash={cfg['dashSpeed']:.0f}]"
                   if preset == "baseline" else
                   f"[掌机手感 run={cfg['runSpeed']:.0f} jump={cfg['jumpVel']:.0f} dash={cfg['dashSpeed']:.0f}]")
            print(f"\n  --- Physics Scale: {preset} {tag} ---")
            stage_results = {}
            for label, d, dj, sl, b1, b2 in stages:
                exf = {"boss3_defeated"} if label.startswith("Stage 4") else None
                vr, vi, _, _ = simulate_world_bfs(rooms, grids, d, dj, sl, b1, b2,
                                                  directives_map=directives_map, extra_flags=exf,
                                                  phys_preset=preset)
                stage_results[label] = (vr, vi)
                al = sorted({ch for (_, ch, _, _) in vi if ch in ("1", "2", "3")})
                bs = sorted({ch for (_, ch, _, _) in vi if ch in ("X", "V", "R")})
                k_cnt = sum(1 for (_, ch, _, _) in vi if ch == "K")
                y_cnt = sum(1 for (_, ch, _, _) in vi if ch == "Y")
                j_cnt = sum(1 for (_, ch, _, _) in vi if ch == "J")
                print(f"  {label:<25}: Rooms={len(vr):>2}/{len(story_rooms)} | Altars={al} | Bosses={bs} | K={k_cnt} J={j_cnt} Y={y_cnt}")

            full_rooms, full_items = stage_results["Stage 4 (Full Endgame)"]
            missing_rooms = sorted(set(story_rooms) - full_rooms)
            if missing_rooms:
                errors.append(f"[{preset}] UNREACHABLE rooms even with all abilities: {missing_rooms}")
            for rid in story_rooms:
                g = grids[rid]
                for r_i, row in enumerate(g):
                    for c_i, ch in enumerate(row):
                        if ch in ("1", "2", "3", "H", "G", "J", "K", "Y", "X", "V", "R"):
                            if (rid, ch, c_i, r_i) not in full_items:
                                errors.append(f"[{preset}] UNREACHABLE item '{ch}' in {rid} at ({c_i},{r_i})!")

            s0_rooms, s0_items = stage_results["Stage 0 (0 Abilities)"]
            s1_rooms, s1_items = stage_results["Stage 1 (+AirDash)"]
            s2_rooms, s2_items = stage_results["Stage 2 (+Dash+DblJmp)"]
            s0_tags = {ch for (_, ch, _, _) in s0_items}
            s1_tags = {ch for (_, ch, _, _) in s1_items}
            s2_tags = {ch for (_, ch, _, _) in s2_items}

            # Zero-softlock checks enforced on EVERY physics preset (high mobility never causes a softlock, only skips)
            softlock_issues = []
            if "1" not in s0_tags:
                softlock_issues.append("Ability #1 (AirDash) is NOT reachable with 0 abilities (softlock!)")
            if "2" not in s1_tags:
                softlock_issues.append("Ability #2 (DoubleJump) is NOT reachable with AirDash!")
            if "3" not in s2_tags:
                softlock_issues.append("Ability #3 (LumenSlam) is NOT reachable with AirDash + DoubleJump!")
            for si in softlock_issues:
                errors.append(f"[{preset}] SOFTLOCK / GATE UNREACHABLE: {si}")

            # Ability-order bypass checks
            order_skips = []
            if "2" in s0_tags:
                order_skips.append("Ability #2 (DoubleJump) bypassed AirDash gate (reachable with 0 abilities)!")
            if "3" in s1_tags:
                order_skips.append("Ability #3 (LumenSlam) bypassed DoubleJump gate!")
            if "X" in s2_tags:
                order_skips.append("Boss #1 (X) bypassed Ability #3 (LumenSlam) gate!")

            for os_msg in order_skips:
                # Sequence-break skips via initial wall-jump (single-wall climb net gain ~108px proven in C++ formula)
                # or Clawline are REAL physics routes, not softlocks. Hard-enforced ONLY under explicit --strict-order
                # (author opts in to wall off speedrun skips). Default mode reports them transparently.
                if strict_order:
                    errors.append(f"GATE ORDER VIOLATION [{preset}]: {os_msg}")
                else:
                    warnings.append(f"SEQUENCE-BREAK NOTE [{preset}] (real initial wall-climb/needle mobility; "
                                    f"use --strict-order to forbid): {os_msg}")

    if warnings:
        print("\nWARNINGS:")
        for w in warnings:
            print(f"  [!] {w}")

    return errors


def render_ppm_preview(rooms: dict, out_path: Path):
    cell_px = 3
    pad = 6
    cols_grid = 3
    room_imgs = []
    for rid, meta in rooms.items():
        grid = load_grid(LEVELS_DIR / meta["file"])
        w = max(len(r) for r in grid) * cell_px
        h = len(grid) * cell_px
        room_imgs.append((rid, grid, w, h))

    col_w = max(item[2] for item in room_imgs) + pad * 2
    row_h = max(item[3] for item in room_imgs) + pad * 2
    rows_grid = (len(room_imgs) + cols_grid - 1) // cols_grid
    W = cols_grid * col_w
    H = rows_grid * row_h

    buf = bytearray([8, 16, 28] * (W * H))
    for idx, (_rid, grid, _rw, _rh) in enumerate(room_imgs):
        gx = (idx % cols_grid) * col_w + pad
        gy = (idx // cols_grid) * row_h + pad
        for r, line in enumerate(grid):
            for c, ch in enumerate(line):
                rgb = TILE_COLORS.get(ch, (12, 22, 36))
                for py in range(cell_px):
                    for px in range(cell_px):
                        ox = gx + c * cell_px + px
                        oy = gy + r * cell_px + py
                        if 0 <= ox < W and 0 <= oy < H:
                            off = (oy * W + ox) * 3
                            buf[off:off + 3] = bytes(rgb)

    out_path.write_bytes(f"P6\n{W} {H}\n255\n".encode("ascii") + bytes(buf))
    print(f"Wrote preview map: {out_path} ({W}x{H})")


def main():
    parser = argparse.ArgumentParser(description="Validate & dual-scale physics BFS-test Glimmerdeep levels.")
    parser.add_argument("--strict-gates", action="store_true", help="Fail on softlocks (ability unreachable at its stage) or Stage-4 full room/item unreachability (dual-scale)")
    parser.add_argument("--phys", choices=["dual", "baseline", "handheld"], default="dual",
                        help="Physics scale(s) to simulate: dual (default, both), baseline (295/635/780), handheld (400/700/900)")
    parser.add_argument("--strict-order", action="store_true",
                        help="Hard-fail on sequence-break skips (ability 2 in S0 / 3 in S1 / Boss X in S2) on selected physics scale(s). "
                             "Off by default because initial single-wall climb & Clawline skips are real physics.")
    parser.add_argument("--preview", type=str, default="", help="Optional output PPM preview image path")
    args = parser.parse_args()

    rooms = parse_world(LEVELS_DIR / "world.txt")
    errors = validate_world(rooms, args.strict_gates, phys_mode=args.phys,
                            strict_order=args.strict_order)
    if args.preview:
        render_ppm_preview(rooms, Path(args.preview))

    if errors:
        print("\nVALIDATION FAILED:")
        for e in errors:
            print(f"  - {e}")
        sys.exit(1)
    print(f"\nALL {len(rooms)} ROOMS VALIDATED SUCCESSFULLY!")


if __name__ == "__main__":
    main()
