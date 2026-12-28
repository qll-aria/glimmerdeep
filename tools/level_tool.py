#!/usr/bin/env python3
"""
Glimmerdeep (萤渊) Level Validator, Conservative Reachability BFS Tester & Map Visualizer.

What IS synced 1:1 with C++ (level.cpp / game_player.cpp / game_core.cpp):
  - Breakable groups: 4-neighbor orthogonal connected components of the SAME char ('B' only with 'B',
    'F' only with 'F'), whole-group atomic break (breakTileGroup / breakTilesInRect group semantics).
  - SpiritNode ('D') butterfly links: explicit '@LINK' targets ONLY for explicitly linked D nodes; otherwise
    all distinct 'B' groups touching the +/-15 col x +/-8 row room-local box (exact C++ nodeLinks rule).
  - Butterfly max range 540px (kButterflyMaxDist) from reachable stand tile to D node.
  - World.txt 'LOCK <dir> <flag> [cr cg cb] [minCoord maxCoord]' coord-range locks and PlayerData world flags
    (has_dash / has_doublejump / has_slam / boss*_defeated), evaluated via isExitLocked(dir, coord).
  - One-shot latching '@LEVER' switches (pd_.flags.set(flag, true)) and '@GATE' open/closed rects (openDx/openDy).

What is STILL NOT a full real-time physics proof (do NOT treat a green run as a substitute for device playtesting):
  - Conservative static jump envelope model: 3-tile single jump (6 with DoubleJump), max 6..13 tile horizontal
    arcs, NO single-wall infinite climb (only <=6-tile two-wall chimney hops), no Clawline needle macro.
    Real handheld feel (jumpVel=700, single-wall climb, Clawline zip) differs from this model.
  - Dynamic mechanism physics (@PLAT moving platforms carrying riders, @UPDRAFT/@CONVEYOR/@WATER/@ICE force
    fields, @CRUMBLE timing) and @ARENA combat-wave locks are NOT trajectory-simulated in the BFS.

Usage:
    python tools/level_tool.py
    python tools/level_tool.py --strict-gates
    python tools/level_tool.py --preview tools/world_preview.ppm
"""

from __future__ import annotations
import argparse
import math
import sys
from collections import deque
from pathlib import Path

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

VALID_ENEMY_WAVE_CHARS = set("cmtke")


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
                       extra_flags: set[str] | None = None):
    """
    Conservative tile-level reachability BFS (static jump envelope model):
      - Jump envelope (NOT upgraded to dual-scale physics yet): 3-tile single jump (6 with DoubleJump),
        6..13 tile horizontal arcs, <=6-tile two-wall chimney hops ONLY (no single-wall climb, no Clawline macro).
      - Exact C++ breakable groups & SpiritNode 'D' nodeLinks pairing (explicit @LINK vs +/-15x+/-8 default B groups),
        butterfly max range kButterflyMaxDist = 540px from reachable tile.
      - Exact C++ data-driven 'LOCK' flags with pixel minCoord/maxCoord and one-shot latching @LEVER flags,
        plus '@GATE' open/closed tile rectangles (Gate openDx/openDy).
      - NOT simulated in BFS: moving platform rider carry (@PLAT), force volumes (@UPDRAFT etc.), crumble timing,
        arena multi-wave combat locks (@ARENA). Use device playtests for those.
    """
    # Per-room broken tile overrides (from Butterfly hacking 'D', group breaks, or has_slam)
    broken_tiles: dict[str, set[tuple[int, int]]] = {rid: set() for rid in grids}
    broken_groups: dict[str, set[int]] = {rid: set() for rid in grids}
    topologies: dict[str, dict] = {}
    for rid, g in grids.items():
        if directives_map is not None:
            dlist = directives_map.get(rid, [])
        else:
            meta = rooms.get(rid, {})
            fpath = LEVELS_DIR / meta["file"] if "file" in meta else None
            _g, dlist = load_room_file(fpath) if fpath and Path(fpath).exists() else (g, [])
        topologies[rid] = build_room_topology(g, dlist)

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

    K_BUTTERFLY_MAX_PX = 540.0  # HeroState::kButterflyMaxDist

    def gate_tile_solid(rid: str, c: int, r: int) -> bool:
        # C++ MovingSolid Gate slides from start (tx,ty) to end (tx+odx, ty+ody) when unlockFlag is set.
        for (tx, ty, w, h, odx, ody, flag) in topologies[rid]["gates"]:
            ox = tx + odx if flag in sim_flags else tx
            oy = ty + ody if flag in sim_flags else ty
            if ox <= c < ox + w and oy <= r < oy + h:
                return True
        return False

    def tile_is_solid(rid: str, c: int, r: int) -> bool:
        g = grids[rid]
        if r < 0 or r >= len(g) or c < 0 or c >= len(g[0]):
            return True
        ch = g[r][c]
        if gate_tile_solid(rid, c, r):
            return True
        if (c, r) in broken_tiles[rid]:
            return False
        if ch in ("#", "%"):
            return True
        if ch == "B":
            return True
        if ch == "F":
            return True
        return False

    def exit_locked_at(rid: str, d: str, coord_px: float) -> bool:
        # Exact Game::isExitLocked(dir, coord) in game_core.cpp (LOCK ranges are world pixels).
        for lk in rooms[rid].get("locks", []):
            if lk["dir"] == d and lk["min_coord"] <= coord_px <= lk["max_coord"] and lk["flag"] not in sim_flags:
                return True
        return False

    def standable(rid: str, c: int, r: int) -> bool:
        g = grids[rid]
        if r < 0 or r >= len(g) or c < 0 or c >= len(g[0]):
            return False
        if tile_is_solid(rid, c, r) or g[r][c] in ("^", "v"):
            return False
        if g[r][c] in ("/", "\\"):
            return True
        if r + 1 >= len(g):
            return False
        below = g[r + 1][c]
        if below in ("-", "/", "\\", "M") or tile_is_solid(rid, c, r + 1):
            return True
        return False

    def break_group_id(rid: str, gid: int) -> bool:
        # Mirrors Game::breakTileGroup(gid): atomic whole-group clear persisted via tile coords.
        if gid <= 0 or gid in broken_groups[rid]:
            return False
        broken_groups[rid].add(gid)
        for (gc, gr) in topologies[rid]["groups"].get(gid, []):
            broken_tiles[rid].add((gc, gr))
        return True

    # Find spawn in r1
    start_pos = None
    g1 = grids["r1"]
    for r, row in enumerate(g1):
        for c, ch in enumerate(row):
            if ch == "P":
                start_pos = ("r1", c, r)
    if start_pos is None:
        return set(), set(), set(), set()

    visited_cells: set[tuple[str, int, int]] = set()
    visited_rooms: set[str] = set()
    reached_items: set[tuple[str, str, int, int]] = set()
    reached_exits: set[tuple[str, str]] = set()

    # Iterative fixpoint so newly hacked/broken B/F walls unlock new BFS paths!
    for _pass in range(8):
        broken_any_new = False
        q = deque()
        if not visited_cells:
            visited_cells.add(start_pos)
            q.append(start_pos)
        else:
            for cell in list(visited_cells):
                q.append(cell)

        max_jump_h = 6 if has_dj else 3
        max_jump_dx = (13 if (has_dash and has_dj) else (10 if has_dash else (8 if has_dj else 6)))

        while q:
            rid, c, r = q.popleft()
            visited_rooms.add(rid)
            g = grids[rid]
            rows, cols = len(g), len(g[0])

            # Check items/altars/bosses within 1 tile reach
            for dr in (-1, 0, 1):
                for dc in (-1, 0, 1):
                    nc, nr = c + dc, r + dr
                    if 0 <= nr < rows and 0 <= nc < cols:
                        ch = g[nr][nc]
                        if ch in ("1", "2", "3", "H", "G", "J", "K", "Y", "X", "V", "R"):
                            reached_items.add((rid, ch, nc, nr))
                        # Ability #3 group break (whole same-type group, exact C++ breakTilesInRect group semantics)
                        if has_slam and ch in ("B", "F") and (nc, nr) not in broken_tiles[rid]:
                            gid = topologies[rid]["group_ids"][nr][nc]
                            if break_group_id(rid, gid):
                                broken_any_new = True

            # One-shot latching @LEVER switches within melee strike reach -> persistent pd_.flags.set(flag, true)
            for (lc, lr, lflag) in topologies[rid]["levers"]:
                if lflag in sim_flags:
                    continue
                if abs(lc - c) <= 2 and abs(lr - r) <= 1:
                    sim_flags.add(lflag)
                    broken_any_new = True

            # Spirit Butterfly hacks SpiritNode 'D' within kButterflyMaxDist (540px) -> ONLY linked groups via nodeLinks!
            for nr in range(max(0, r - 17), min(rows, r + 18)):
                for nc in range(max(0, c - 17), min(cols, c + 18)):
                    if g[nr][nc] == "D" and (nc, nr) not in broken_tiles[rid]:
                        if ((nc - c) * TILE_PX) ** 2 + ((nr - r) * TILE_PX) ** 2 <= K_BUTTERFLY_MAX_PX * K_BUTTERFLY_MAX_PX:
                            broken_tiles[rid].add((nc, nr))  # C++ persists D tileKey in brokenTiles too
                            broke_new = True
                            for gid in topologies[rid]["node_links"].get((nc, nr), []):
                                if break_group_id(rid, gid):
                                    broke_new = True
                            if broke_new:
                                broken_any_new = True

            def enqueue(trid: str, tc: int, tr: int):
                if (trid, tc, tr) not in visited_cells:
                    visited_cells.add((trid, tc, tr))
                    q.append((trid, tc, tr))

            # Check room exits from boundary-adjacent reachable tiles (exact C++ isExitLocked(dir, coord))
            for ex in rooms[rid]["exits"]:
                d = ex["dir"]
                px = (c + 0.5) * TILE_PX
                py = (r + 0.5) * TILE_PX
                triggered = False
                carry = 0.0
                if d == "left" and c <= 1 and ex["min_coord"] <= py <= ex["max_coord"] and not tile_is_solid(rid, 0, r) and not exit_locked_at(rid, d, py):
                    triggered, carry = True, py
                elif d == "right" and c >= cols - 2 and ex["min_coord"] <= py <= ex["max_coord"] and not tile_is_solid(rid, cols - 1, r) and not exit_locked_at(rid, d, py):
                    triggered, carry = True, py
                elif d == "top" and r <= 2 and ex["min_coord"] <= px <= ex["max_coord"] and not tile_is_solid(rid, c, 0) and not exit_locked_at(rid, d, px):
                    triggered, carry = True, px
                elif d == "bottom" and r >= rows - 2 and ex["min_coord"] <= px <= ex["max_coord"] and not tile_is_solid(rid, c, rows - 1) and not exit_locked_at(rid, d, px):
                    triggered, carry = True, px
                if triggered:
                    trid = ex["target"]
                    reached_exits.add((rid, trid))
                    tg = grids[trid]
                    trows, tcols = len(tg), len(tg[0])
                    td = ex["target_dir"]
                    # Find matching reverse exit bounds in destination
                    tmin, tmax = 0.0, 99999.0
                    for rev in rooms[trid]["exits"]:
                        if rev["dir"] == td and rev["target"] == rid:
                            tmin, tmax = rev["min_coord"], rev["max_coord"]
                            break
                    if td in ("left", "right"):
                        ec = 0 if td == "left" else tcols - 1
                        ic = 1 if td == "left" else tcols - 2
                        for rr in range(1, trows - 1):
                            ry = (rr + 0.5) * TILE_PX
                            if tmin <= ry <= tmax and not tile_is_solid(trid, ec, rr) and not tile_is_solid(trid, ic, rr):
                                enqueue(trid, ic, rr)
                    elif td == "top":
                        for cc in range(1, tcols - 1):
                            cx = (cc + 0.5) * TILE_PX
                            if tmin <= cx <= tmax and not tile_is_solid(trid, cc, 0) and not tile_is_solid(trid, cc, 1):
                                enqueue(trid, cc, 1)
                    elif td == "bottom":
                        for cc in range(1, tcols - 1):
                            cx = (cc + 0.5) * TILE_PX
                            if tmin <= cx <= tmax and not tile_is_solid(trid, cc, trows - 1) and not tile_is_solid(trid, cc, trows - 2):
                                enqueue(trid, cc, max(1, trows - 3))

            # 1. Walk left/right on ground (and step smoothly up/down 45-degree slopes '/' '\')
            for dc in (-1, 1):
                nc = c + dc
                if 0 <= nc < cols and not tile_is_solid(rid, nc, r) and g[r][nc] not in ("^", "v"):
                    if standable(rid, c, r) or standable(rid, nc, r):
                        enqueue(rid, nc, r)
                if g[r][c] in ("/", "\\") and 0 <= nc < cols:
                    for dr in (-1, 1):
                        nr = r + dr
                        if 0 <= nr < rows and not tile_is_solid(rid, nc, nr) and g[nr][nc] not in ("^", "v"):
                            if standable(rid, nc, nr):
                                enqueue(rid, nc, nr)

            # Gravity drop (including dropping through OneWay '-'), mild fall drift (+/- 1 col per 2 rows)
            if r + 1 < rows and not tile_is_solid(rid, c, r + 1) and g[r + 1][c] not in ("^", "v"):
                enqueue(rid, c, r + 1)
                if not standable(rid, c, r) and (r % 2 == 0):
                    for dc in (-1, 1):
                        nc = c + dc
                        if 0 <= nc < cols and not tile_is_solid(rid, nc, r + 1) and g[r + 1][nc] not in ("^", "v"):
                            enqueue(rid, nc, r + 1)

            # 2. Jump / DoubleJump / AirDash arcs calibrated to exact C++ physics:
            #    Single jump: 3 tiles up, 6 tiles across (213px = 6.65 tiles)
            #    AirDash:     +4 tiles across (342px = 10.7 tiles -> 9-10 tile gaps!)
            #    DoubleJump:  6 tiles up (202px = 6.3 tiles), 8 tiles across
            on_mush = (r + 1 < rows and g[r + 1][c] == "M") or (g[r][c] == "M")
            near_pogo = any(
                0 <= r + dr < rows and 0 <= c + dc < cols and g[r + dr][c + dc] == "O"
                for dr in (-1, 0, 1, 2) for dc in (-1, 0, 1)
            )
            if standable(rid, c, r) or on_mush or near_pogo:
                jh = max_jump_h + (3 if on_mush else 0) + (2 if near_pogo else 0)
                jdx = max_jump_dx + (2 if on_mush else 0)
                top_clear = 0
                for step in range(1, jh + 1):
                    if r - step < 0 or tile_is_solid(rid, c, r - step) or g[r - step][c] == "v":
                        break
                    top_clear = step
                    if standable(rid, c, r - step) or r - step <= 2:
                        enqueue(rid, c, r - step)
                # Landing targets reachable along parabolic arc without double-counting falling drift
                for dy in range(-top_clear, 2):
                    nr = r + dy
                    if nr < 0 or nr >= rows:
                        continue
                    horiz_lim = max(2, jdx - max(0, -dy - 1))
                    for direction in (-1, 1):
                        blocked = False
                        for step in range(1, horiz_lim + 1):
                            nc = c + direction * step
                            if nc < 0 or nc >= cols or tile_is_solid(rid, nc, nr) or g[nr][nc] in ("^", "v"):
                                blocked = True
                                break
                            # Only land on valid surfaces, bounce/pogo objects, or room exits (prevents mid-air double-jump chaining!)
                            if standable(rid, nc, nr) or g[nr][nc] in ("O", "M") or nr <= 2 or nc <= 1 or nc >= cols - 2:
                                enqueue(rid, nc, nr)
                            elif any(0 <= nr + pr < rows and 0 <= nc + pc < cols and g[nr + pr][nc + pc] == "O"
                                     for pr in (0, 1, 2) for pc in (-1, 0, 1)):
                                enqueue(rid, nc, nr)
                            # Also allow grabbing a vertical wall for opposite-wall chimney jumps
                            elif (nc > 0 and tile_is_solid(rid, nc - 1, nr)) or (nc + 1 < cols and tile_is_solid(rid, nc + 1, nr)):
                                enqueue(rid, nc, nr)
                        if blocked:
                            continue

            # 3. Alternating TWO-WALL chimney climb (STRICTLY requires opposite solid walls within <= 6 tiles!)
            left_wall = (c > 0 and tile_is_solid(rid, c - 1, r))
            right_wall = (c + 1 < cols and tile_is_solid(rid, c + 1, r))
            if left_wall or right_wall:
                opp_dir = 1 if left_wall else -1
                for dist in range(1, 7):
                    oc = c + opp_dir * dist
                    if oc < 0 or oc >= cols:
                        break
                    if tile_is_solid(rid, oc, r):
                        # Found opposite wall at `oc`! Climb upward inside the chimney!
                        for climb in (1, 2, 3):
                            nr = r - climb
                            nc = oc - opp_dir
                            if 0 <= nr < rows and 0 <= nc < cols and not tile_is_solid(rid, nc, nr) and g[nr][nc] not in ("^", "v"):
                                enqueue(rid, nc, nr)
                        break

        if not broken_any_new:
            break

    return visited_rooms, reached_items, reached_exits, broken_tiles


def validate_world(rooms: dict, strict_gates: bool) -> list[str]:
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
        notable = ", ".join(f"{k}:{v}" for k, v in counts.items() if k in "123HGJKY%DTLScmtkeXVRBFMO")
        print(f"{rid:<8} {cols:>2}x{rows:<2}   {scr:>4.1f}   {meta['biome']:<8} {exits_str:<28} {notable}")

    total_screens = story_tiles / (SCREEN_W_TILES * SCREEN_H_TILES)
    story_rooms = [r for r in rooms if r != "r_cliff"]
    print("-" * 96)
    print(f"Story World: {len(story_rooms)} rooms | Area={total_screens:.1f} screens^2 | Abilities={sorted(abilities)} | "
          f"Shrines={shrines} | H={hp_vessels} G={shards} J={marrows} K={skill_crystals} Y(Jades)={jade_chests} | "
          f"Bosses={bosses} | Directives={total_directives}")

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

    # 3. Multi-Stage Physics Reachability BFS Audit!
    if "r1" in grids:
        print("\n=== PHYSICS BFS PROGRESSION & GATE AUDIT ===")
        print("  Model scope: static conservative jump envelope (NOT dual-scale physics yet; no Clawline/single-wall macro).")
        print("  Synced with C++: same-type break groups, D nodeLinks, 540px butterfly range, LOCK coord ranges, levers & gates.")
        print("  Not trajectory-simulated: @PLAT rider carry, @UPDRAFT/force volumes, @CRUMBLE timing, @ARENA wave locks.")
        stages = [
            ("Stage 0 (0 Abilities)", False, False, False, False, False),
            ("Stage 1 (+AirDash)",    True,  False, False, False, False),
            ("Stage 2 (+Dash+DblJmp)",True,  True,  False, False, False),
            ("Stage 3 (+All 3 + Boss1)", True, True, True, True, False),
            ("Stage 4 (Full Endgame)",True,  True,  True,  True,  True),
        ]
        stage_results = {}
        for label, d, dj, sl, b1, b2 in stages:
            exf = {"boss3_defeated"} if label.startswith("Stage 4") else None
            vr, vi, _, _ = simulate_world_bfs(rooms, grids, d, dj, sl, b1, b2,
                                              directives_map=directives_map, extra_flags=exf)
            stage_results[label] = (vr, vi)
            al = sorted({ch for (_, ch, _, _) in vi if ch in ("1", "2", "3")})
            bs = sorted({ch for (_, ch, _, _) in vi if ch in ("X", "V", "R")})
            k_cnt = sum(1 for (_, ch, _, _) in vi if ch == "K")
            y_cnt = sum(1 for (_, ch, _, _) in vi if ch == "Y")
            j_cnt = sum(1 for (_, ch, _, _) in vi if ch == "J")
            print(f"  {label:<25}: Rooms={len(vr):>2}/{len(story_rooms)} | Altars={al} | Bosses={bs} | K={k_cnt} J={j_cnt} Y={y_cnt}")

        # Verify 100% reachability at Full Endgame (NO softlocks!)
        full_rooms, full_items = stage_results["Stage 4 (Full Endgame)"]
        missing_rooms = sorted(set(story_rooms) - full_rooms)
        if missing_rooms:
            errors.append(f"UNREACHABLE rooms even with all abilities: {missing_rooms}")

        # Verify every single collectible/altar/boss in story rooms is reachable!
        for rid in story_rooms:
            g = grids[rid]
            for r_i, row in enumerate(g):
                for c_i, ch in enumerate(row):
                    if ch in ("1", "2", "3", "H", "G", "J", "K", "Y", "X", "V", "R"):
                        if (rid, ch, c_i, r_i) not in full_items:
                            errors.append(f"UNREACHABLE item '{ch}' in {rid} at ({c_i},{r_i})!")

        # Gate strictness audit
        s0_rooms, s0_items = stage_results["Stage 0 (0 Abilities)"]
        s1_rooms, s1_items = stage_results["Stage 1 (+AirDash)"]
        s2_rooms, s2_items = stage_results["Stage 2 (+Dash+DblJmp)"]
        s0_tags = {ch for (_, ch, _, _) in s0_items}
        s1_tags = {ch for (_, ch, _, _) in s1_items}
        s2_tags = {ch for (_, ch, _, _) in s2_items}

        gate_issues = []
        if "1" not in s0_tags:
            gate_issues.append("Ability #1 (AirDash) is NOT reachable with 0 abilities (softlock!)")
        if "2" in s0_tags:
            gate_issues.append("Ability #2 (DoubleJump) bypassed AirDash gate (reachable with 0 abilities)!")
        if "2" not in s1_tags:
            gate_issues.append("Ability #2 (DoubleJump) is NOT reachable with AirDash!")
        if "3" in s1_tags:
            gate_issues.append("Ability #3 (LumenSlam) bypassed DoubleJump gate!")
        if "3" not in s2_tags:
            gate_issues.append("Ability #3 (LumenSlam) is NOT reachable with AirDash + DoubleJump!")
        if "X" in s2_tags:
            gate_issues.append("Boss #1 (X) bypassed Ability #3 (LumenSlam) gate!")

        if gate_issues:
            for gi in gate_issues:
                if strict_gates:
                    errors.append("GATE VIOLATION: " + gi)
                else:
                    warnings.append("GATE WARNING: " + gi)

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
    parser = argparse.ArgumentParser(description="Validate & BFS-test Glimmerdeep Metroidvania levels.")
    parser.add_argument("--strict-gates", action="store_true", help="Fail if ability progression gates can be bypassed")
    parser.add_argument("--preview", type=str, default="", help="Optional output PPM preview image path")
    args = parser.parse_args()

    rooms = parse_world(LEVELS_DIR / "world.txt")
    errors = validate_world(rooms, args.strict_gates)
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
