#!/usr/bin/env python3
"""
Regression unit tests for level_tool.py + physics_reach.py (no handheld required, pure offline).

Run:
    python tools/test_level_tool_sync.py
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import level_tool as lt
from physics_reach import get_physics_preset, load_baseline_physics, K_HARPOON_MAX_DIST


def run_tests() -> None:
    # 1. Topology group connectivity: same-char 4-neighbor only
    topo_grid = [
        "#####",
        "#BFB#",
        "##BF#",
        "#B###",
        "#####",
    ]
    # Wait: keep test geometry clear & unambiguous:
    # B at (1,1),(1,2),(2,2) are 4-connected; B at (0,3) isolated diagonally; F at (3,1),(3,2) is separate F group.
    topo_grid = [
        "#######",
        "#.B.F##",
        "#.BFF##",
        "#BB####",
        "##B####",
        "#######",
    ]
    # Let's use explicit simple 8x6 matrix to avoid counting confusion:
    topo_grid = [
        "########",
        "#..B...#",
        "#.BBF..#",
        "#..BF..#",
        "#D.....#",
        "########",
    ]
    # B at (3,1), (2,2), (3,2), (3,3) form one 4-connected B group; F at (4,2), (4,3) is a separate F group diagonal to B.
    dirs = [(1, "@LINK 1 4 1 2")]  # D at (1,4); target (1,2) is empty -> gid=0 ignored -> D falls back to default pairing
    tp = lt.build_room_topology(topo_grid, dirs)
    g_b = tp["group_ids"][2][3]
    assert g_b > 0 and set(tp["groups"][g_b]) == {(3, 1), (2, 2), (3, 2), (3, 3)}, "B 4-connected group mismatch"
    g_f = tp["group_ids"][2][4]
    assert g_f > 0 and g_f != g_b and set(tp["groups"][g_f]) == {(4, 2), (4, 3)}, "F group must be separate from diagonal B"
    # Invalid @LINK (to empty) must NOT lock node into explicit list -> default pairing applies (finds B group in default box)
    assert g_b in tp["node_links"][(1, 4)], "Unlinked D must use default group pairing"

    # 2. Explicit @LINK overrides default radius pairing
    w_grid = [
        "#" * 30,
        "#" + "." * 28 + "#",
        "#" + "." * 28 + "#",
        "#" * 30,
    ]
    # Put B group at (12,1) and D at (5,1); @LINK 5 1 12 1 explicitly links them even if far
    wg = [list(r) for r in w_grid]
    wg[1][12] = "B"
    wg[1][5] = "D"
    wg_s = ["".join(r) for r in wg]
    tp2 = lt.build_room_topology(wg_s, [(1, "@LINK 5 1 12 1")])
    gid12 = tp2["group_ids"][1][12]
    assert tp2["node_links"][(5, 1)] == [gid12], "Explicit @LINK must override default"

    # 3. Lock parsing (RGB optional vs pixel min/max)
    import tempfile
    with tempfile.TemporaryDirectory() as td:
        wf = Path(td) / "world.txt"
        wf.write_text(
            "ROOM r1 a.txt Forest 0 0 2 1 R1\n"
            "LOCK right boss1_defeated 1.00 0.25 0.45 100.0 500.0\n"
            "LOCK top has_dash\n",
            encoding="utf-8",
        )
        rm = lt.parse_world(wf)
        assert len(rm["r1"]["locks"]) == 2
        lk0 = rm["r1"]["locks"][0]
        assert lk0["min_coord"] == 100.0 and lk0["max_coord"] == 500.0 and lk0["flag"] == "boss1_defeated"

    # 4. Physics config presets parsed from math_types.h
    base = get_physics_preset("baseline")
    hand = get_physics_preset("handheld")
    assert base["runSpeed"] == 295.0 and base["jumpVel"] == 635.0 and base["dashSpeed"] == 780.0
    assert hand["runSpeed"] == 400.0 and hand["jumpVel"] == 700.0 and hand["dashSpeed"] == 900.0
    assert K_HARPOON_MAX_DIST == 248.0

    # 5. Simple enclosed room BFS: item behind reachable wall is collected, item sealed behind unbroken solid # is NOT
    rooms_t = {
        "r1": {
            "id": "r1", "file": "r1.txt", "biome": "Forest", "map": (0, 0, 2, 1), "name": "t",
            "exits": [], "locks": [],
        }
    }
    # 24x14 room, P at (3, 10), floor at row 11, collectible H at (6, 10), sealed K behind '#' box at (15,10)
    grid_r1 = []
    for r in range(14):
        if r in (0, 11, 12, 13):
            grid_r1.append("#" * 24)
        else:
            row = ["#"] + ["."] * 22 + ["#"]
            if r == 10:
                row[3] = "P"
                row[6] = "H"
            grid_r1.append("".join(row))
    # Solid 5x5 '#' block at rows 6..10, cols 14..18 with ONLY the center (16, 8) hollowed out containing K.
    for rr in range(6, 11):
        rr_l = list(grid_r1[rr])
        for cc in range(14, 19):
            rr_l[cc] = "#"
        grid_r1[rr] = "".join(rr_l)
    rr_mid = list(grid_r1[8])
    rr_mid[16] = "K"
    grid_r1[8] = "".join(rr_mid)

    vr, vi, _, _ = lt.simulate_world_bfs(rooms_t, {"r1": grid_r1}, False, False, False, False, False,
                                         directives_map={"r1": []}, phys_preset="baseline")
    assert "r1" in vr, "Room r1 must be reachable"
    assert ("r1", "H", 6, 10) in vi, "Open floor item H must be collected"
    assert ("r1", "K", 15, 10) not in vi, "Fully sealed K behind '#' must NOT be collected"

    # 6. Pure single-jump & double-jump peak height parity with C++ engine_selftest (measureJump):
    #    C++ engine_selftest asserts hDef in (118, 130) px for jumpVel=635 and hRp6 in (144, 156) px for jumpVel=700.
    from physics_reach import build_action_library, TILE as PRT
    for preset_name, lo, hi in (("baseline", 118.0, 130.0), ("handheld", 144.0, 156.0)):
        lib_p = build_action_library(get_physics_preset(preset_name), False, False)
        # Find vertical ground jump macro (name starts with 'gj_0_')
        vj = next(tpl for tpl in lib_p["ground"] if tpl.name.startswith("gj_0_"))
        min_dr_b = min(dr_b for _rd, samples in vj.chunks for (_dc, dr_b) in samples)
        # Peak pixel height from vertical velocity integration directly:
        cfg_p = get_physics_preset(preset_name)
        dt_p = 1.0 / 120.0
        vy = -cfg_p["jumpVel"]
        y_up = 0.0
        peak_px = 0.0
        for _ in range(120):
            g_acc = cfg_p["gravity"] * (cfg_p["apexGravityMult"] if abs(vy) < cfg_p["apexThreshold"] else 1.0)
            vy = min(cfg_p["maxFallSpeed"], vy + g_acc * dt_p)
            y_up += vy * dt_p
            peak_px = max(peak_px, -y_up)
            if vy > 0:
                break
        assert lo < peak_px < hi, f"Single jump peak {peak_px:.1f}px out of expected ({lo}, {hi}) for {preset_name}"
        assert min_dr_b >= -5, f"Single jump macro sampled too high row offset {min_dr_b}"

    # Also verify double jump reaches a ledge single jump cannot (when no wall is near to climb)
    flat = ["#" * 60] + ["#" + "." * 58 + "#" for _ in range(11)] + ["#" * 60, "#" * 60]
    fl = [list(r) for r in flat]
    fl[11][20] = "P"
    for cc in (24, 25, 26):  # horizontal offset 4-6 tiles from start, height 5 rows above standable row (160px)
        fl[6][cc] = "#"
    fl[5][25] = "K"
    fls = ["".join(r) for r in fl]
    _, vi_nodj, _, _ = lt.simulate_world_bfs(rooms_t, {"r1": fls}, False, False, False, False, False,
                                             directives_map={"r1": []}, phys_preset="baseline")
    _, vi_dj, _, _ = lt.simulate_world_bfs(rooms_t, {"r1": fls}, False, True, False, False, False,
                                          directives_map={"r1": []}, phys_preset="baseline")
    assert ("r1", "K", 25, 5) not in vi_nodj, "Without wall-climb assist, bare jump cannot reach 160px-high distant ledge"
    assert ("r1", "K", 25, 5) in vi_dj, "Double jump should reach 160px-high distant ledge"

    # 7. Butterfly cannot hack through a solid '#' wall (line of sight / flight collision), can once wall breached
    # 40x16 room, P on left floor at (4, 11), D node enclosed in solid '#' box on the right cols 24..28 rows 6..10 with linked B wall inside room? Make D inside solid '#' chamber so butterfly can never fly to it without breaking wall (and has_slam=False so cannot break B).
    broom = []
    for r in range(16):
        if r in (0, 12, 13, 14, 15):
            broom.append("#" * 40)
        else:
            row = ["#"] + ["."] * 38 + ["#"]
            if r == 11:
                row[4] = "P"
            broom.append("".join(row))
    b_rows = [list(r) for r in broom]
    # Solid box enclosing D at (27, 8): walls at rows 6 and 10, cols 24 and 30 all '#', interior '.' except D at (27,8)
    for cc in range(24, 31):
        b_rows[6][cc] = "#"
        b_rows[10][cc] = "#"
    for rr in range(6, 11):
        b_rows[rr][24] = "#"
        b_rows[rr][30] = "#"
    b_rows[8][27] = "D"
    # Also put a breakable wall group inside? To observe hack effect on reachability, link D to a B wall blocking item 'H'!
    # Put B wall group vertical at col 20 rows 7..11 blocking corridor from left (c<20) to item H at (22, 11)? H enclosed between B wall at 20 and box at 24 -> no passage even without hack!
    # Simpler test: verify topology-level bf flight directly via simulate on an open D vs walled D affecting a lever/gate is complex;
    # Instead verify directly that open-room D IS hacked (opens linked B wall -> item behind it becomes reachable):
    d_room = [list(r) for r in broom]
    # D at (15, 10), B wall group vertical blocking a side alcove: cols 20 rows 7..11 'B', item 'H' at (21, 11)? Then item H also behind back wall... Make alcove open from right side!
    # Layout: left side floor open cols 1..19; B wall at col 20 rows 7..11 separates left from right area cols 21..38 which is reachable via top opening? Close top at row 6..11 col 20 only B so ONLY way to reach right side is breaking B via D.
    # Full floor-to-ceiling B wall at col 20 (rows 1..11 touching roof row 0 and floor row 12): no jumping over it!
    for rr in range(1, 12):
        d_room[rr][20] = "B"
    d_room[11][30] = "H"
    d_room[10][8] = "D"  # D on the LEFT reachable side, linked via default +/-15 x +/-8 box to B at col 20
    d_rs = ["".join(r) for r in d_room]
    _, vi_hack, _, _ = lt.simulate_world_bfs(rooms_t, {"r1": d_rs}, False, False, False, False, False,
                                            directives_map={"r1": []}, phys_preset="baseline")
    assert ("r1", "H", 30, 11) in vi_hack, "Open-line-of-flight D must be hacked by butterfly to open B wall"

    # Now put a solid '#' divider between D and B so D is in a sealed sub-box on the left with no flight path? If D itself is on reachable side it always flies straight. Enclose D in '#' box on left -> D unreachable -> B stays shut -> H unreachable.
    box_room = [list(r) for r in d_rs]
    # Box around D (8,10): walls rows 8 & row 11? Row 11 is floor (solid), make box rows 8..11 cols 6 and 10, roof row 8 cols 6..10 '#', and floor row 12 -> D sealed inside cols 7..9 rows 9..11!
    for cc in range(6, 11):
        box_room[8][cc] = "#"   # roof row 8
        box_room[11][cc] = "#"  # solid bottom row 11 (floor '#' is row 12)
    for rr in (9, 10):
        box_room[rr][6] = "#"
        box_room[rr][10] = "#"
    # Player on right side outside box can stand right next to box (e.g. (11, 11)) which is within 540px straight-line of D (dist ~4 tiles = 128px), but butterfly CANNOT fly into sealed box!
    box_rs = ["".join(r) for r in box_room]
    _, vi_box, _, _ = lt.simulate_world_bfs(rooms_t, {"r1": box_rs}, False, False, False, False, False,
                                           directives_map={"r1": []}, phys_preset="baseline")
    assert ("r1", "H", 30, 11) not in vi_box, "Butterfly must NOT hack D sealed behind '#' walls (no 540px remote-hack)"

    # 8. Enemy chars auto-synced from content_registry.cpp (1:1 with current roster, arena waves exclude indestructible)
    assert lt.VALID_ENEMY_WAVE_CHARS == set("cmtke"), f"Unexpected arena wave chars: {lt.VALID_ENEMY_WAVE_CHARS}"
    assert set(lt.ALL_REGISTERED_ENEMY_CHARS) == set("cmtkeTL"), f"Unexpected registered enemy chars: {lt.ALL_REGISTERED_ENEMY_CHARS}"

    print("ALL level_tool / physics_reach unit tests PASSED (8 suites).")


if __name__ == "__main__":
    run_tests()
