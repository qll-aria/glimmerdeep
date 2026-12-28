#!/usr/bin/env python3
"""
Glimmerdeep (萤渊) v0.0 Expanded 18-Room (~60 Screens) World Generator.
Generates strictly rectangular, zero-space ASCII room files with:
  - 18 interconnected Story Rooms (~58-62 screens^2) + Trial Cliff
  - Sealed floor-to-ceiling BreakableWalls (B) & BreakableFloors (F)
  - OneWay safety grates (----) across every vertical bottom exit (zero falling loops!)
  - 4 distinct Spirit Butterfly puzzle chambers (r1, r3, r5, r11)
  - 12 Ancient Jade Chests ('Y') + 2 Boss Drop Jades + 2 Starters = 16 Jades
  - 10 Skill Crystals ('K') + 3 Heart Shards ('G') + 3 Altars(1) + 3 Bosses(2) = 22 Skill Points
  - 3 MaxHP Vessels ('H') + 4 Jade Marrows ('J') + 5 Save Shrines ('S')
"""

from __future__ import annotations
from pathlib import Path

LEVELS_DIR = Path(__file__).resolve().parent.parent / "app" / "src" / "main" / "assets" / "levels"


class Grid:
    def __init__(self, cols: int, rows: int, header: str):
        self.cols = cols
        self.rows = rows
        self.header = header
        self.cells = [["." for _ in range(cols)] for _ in range(rows)]
        # Thick 2-tile outer shell by default
        self.fill(0, 0, cols - 1, 1, "#")
        self.fill(0, rows - 2, cols - 1, rows - 1, "#")
        self.fill(0, 0, 1, rows - 1, "#")
        self.fill(cols - 2, 0, cols - 1, rows - 1, "#")

    def set(self, c: int, r: int, ch: str):
        if 0 <= r < self.rows and 0 <= c < self.cols:
            self.cells[r][c] = ch

    def fill(self, c0: int, r0: int, c1: int, r1: int, ch: str):
        for r in range(max(0, r0), min(self.rows, r1 + 1)):
            for c in range(max(0, c0), min(self.cols, c1 + 1)):
                self.cells[r][c] = ch

    def hline(self, c0: int, c1: int, r: int, ch: str):
        self.fill(c0, r, c1, r, ch)

    def vline(self, c: int, r0: int, r1: int, ch: str):
        self.fill(c, r0, c, r1, ch)

    def open_left(self, r0: int, r1: int):
        self.fill(0, r0, 1, r1, ".")

    def open_right(self, r0: int, r1: int):
        self.fill(self.cols - 2, r0, self.cols - 1, r1, ".")

    def open_top(self, c0: int, c1: int):
        self.fill(c0, 0, c1, 1, ".")

    def open_bottom(self, c0: int, c1: int, safety_grate: bool = True):
        self.fill(c0, self.rows - 2, c1, self.rows - 1, ".")
        if safety_grate:
            self.hline(c0, c1, self.rows - 2, "-")

    def save(self, filename: str):
        lines = [f"// {self.header}"] + ["".join(row) for row in self.cells]
        (LEVELS_DIR / filename).write_text("\n".join(lines) + "\n", encoding="utf-8")


def build_all():
    # =========================================================================
    # R1: 醒光古树 · AWAKENING TREE (64x28 = 3.5 scr^2)
    # Hub: Spawn P, Shrine S, Butterfly Puzzle #1 (J#1), Upper H (from R8),
    #      High DoubleJump secret alcove (Y: Windstrider), Bottom FFFF -> R9
    # =========================================================================
    g = Grid(64, 28, "R1 醒光古树 (中枢枢纽: 灵泉S + 灵蝶风道密室J#1 + 顶部H捷径 + 高台玉匣Y[疾行御影玉] + 底部FFFF直入深渊R9)")
    g.open_left(20, 23)     # -> R5 right
    g.open_right(20, 23)    # -> R2 left
    g.open_top(8, 12)       # -> R8 right (high ceiling, requires coming from R8 or DoubleJump!)
    g.fill(28, 25, 32, 27, "F")  # Golden Seal Floor -> R9 top (3 rows thick + open row 27)
    g.hline(28, 32, 27, ".")     # Bottom opening beneath F (unbroken F blocks passage!)

    # Main ground level (row 24..27 solid except F shaft 28..32 and spike decorative pit 6..12)
    g.fill(2, 24, 61, 27, "#")
    g.fill(6, 24, 12, 24, ".")
    g.hline(6, 12, 25, "^")
    g.hline(8, 10, 22, "-")  # Safe bridge over early spikes
    g.fill(28, 24, 32, 26, "F")
    g.hline(28, 32, 27, ".")

    # Spawn & Shrine safely on right-center sanctuary
    g.set(38, 23, "S")
    g.set(42, 23, "P")
    g.hline(35, 45, 24, "#")

    # Mid-level tree branches (clear sky above row 18 so zero head-bonk reaching Butterfly #1!)
    g.hline(43, 50, 21, "-")
    g.hline(42, 48, 18, "-")
    # Butterfly Puzzle #1 (Classic intro duct on far right mid-height: cols 50..61, rows 11..16)
    g.fill(49, 11, 61, 16, "#")
    g.fill(50, 12, 60, 15, ".")
    g.set(49, 12, "%")       # Spirit Vent
    g.set(58, 12, "D")       # Spirit Node
    g.vline(49, 13, 15, "B") # Sealed B gate (opened by Butterfly hacking D!)
    g.set(57, 14, "J")       # Jade Marrow #1
    g.hline(43, 48, 15, "-") # Standing ledge right outside duct (clear jump from row 18!)

    # Left-side high DoubleJump secret gallery -> Jade Chest Y (Windstrider)
    g.hline(16, 22, 20, "-")
    g.hline(14, 19, 15, "-")  # 5-tile vertical jump from row 20 -> requires DoubleJump!
    g.fill(4, 10, 16, 11, "#")
    g.set(7, 9, "Y")          # Jade Chest #1 (Windstrider) — requires DoubleJump!

    # Upper canopy (from R8 right exit top opening cols 8..12, rows 0..1) -> MaxHP Vessel H
    g.fill(20, 6, 34, 7, "#")
    g.set(27, 5, "H")         # MaxHP Vessel #1 (from R8 shortcut or DoubleJump canopy!)
    g.hline(10, 16, 8, "-")
    g.hline(34, 40, 10, "-")  # Drop-down branch from upper canopy back toward center
    g.save("r1_awakening_tree.txt")

    # =========================================================================
    # R2: 苔径浅窟 · MOSS HOLLOW (64x24 = 3.0 scr^2)
    # Multi-tier forest glade: early combat (c, m), canopy K, B-sealed Y#2,
    # bottom grate -> R4 (with AirDash shortcut return!)
    # =========================================================================
    g = Grid(64, 24, "R2 苔径浅窟 (森林双层浅窟: 顶部灵晶K + 裂墙密室玉匣Y[荆棘微光玉] + 底部直通R4)")
    g.open_left(17, 20)     # -> R1 right
    g.open_right(17, 20)    # -> R3 upper-left
    g.open_bottom(28, 33, safety_grate=True)  # -> R4 top

    g.fill(2, 21, 61, 23, "#")
    g.fill(28, 21, 33, 23, ".")
    g.hline(28, 33, 22, "-")  # OneWay grate right at bottom lip (zero falling loop!)

    # Mid-ground terrain & enemies
    g.fill(14, 17, 22, 18, "#")
    g.set(18, 16, "c")
    g.fill(38, 17, 48, 18, "#")
    g.set(43, 16, "c")
    g.set(26, 12, "m")
    g.set(52, 13, "m")

    # Climbable forest tiers to upper Skill Crystal K (Stage 0 reachable with clean jumps!)
    g.hline(8, 13, 18, "-")
    g.hline(15, 21, 14, "-")
    g.hline(24, 31, 11, "-")
    g.hline(34, 42, 9, "-")
    g.set(38, 8, "K")         # Skill Crystal #1

    # Sealed B-wall secret vault on upper-right (cols 52..61, rows 4..10) -> Jade Chest Y#2 (ThornsOfAgony)
    g.fill(51, 3, 61, 11, "#")
    g.fill(52, 4, 60, 10, ".")
    g.vline(51, 5, 10, "B")   # Fully sealed floor-to-ceiling B wall (requires Ability #3!)
    g.hline(45, 50, 10, "-")
    g.set(57, 9, "Y")         # Jade Chest #2 (ThornsOfAgony)
    g.save("r2_moss_hollow.txt")

    # =========================================================================
    # R3: 荧光涧谷 · LUMEN RAVINE (66x28 = 3.6 scr^2)
    # Upper exit -> R2, Lower exit -> R4, Spike Canyon + PogoBuds -> G#1,
    # Butterfly Puzzle #2 (winding duct maze -> J#2), lower cavern -> Y#3 (SharpShadow)
    # =========================================================================
    g = Grid(66, 28, "R3 荧光涧谷 (双层荧光峡谷: 上层花苞下劈取G#1 + 迷宫风道灵蝶密室J#2 + 深谷暗影玉匣Y[暗影玄玉])")
    g.open_left(8, 11)      # Upper-left -> R2 right (y: 256..384)
    g.open_left(21, 24)     # Lower-left -> R4 right (y: 672..800)

    # Upper canyon platform & wide spike gorge (cols 14..46) with PogoBud O chain!
    g.fill(2, 12, 14, 14, "#")
    g.fill(46, 12, 63, 14, "#")
    g.fill(15, 13, 45, 14, "#")
    g.hline(15, 45, 12, "^")
    # PogoBuds + small islands across upper gorge
    g.set(20, 9, "O")
    g.hline(25, 29, 10, "-")
    g.set(34, 9, "O")
    g.set(41, 9, "O")
    # High eastern shrine ledge with G#1 (requires crossing upper gorge, NOT wall-climbing!)
    g.fill(52, 7, 62, 8, "#")
    g.hline(47, 51, 9, "-")
    g.set(58, 6, "G")         # Heart Shard #1

    # Drop-down shaft from upper-east (cols 48..52) into lower ravine (rows 15..25)
    g.fill(47, 12, 51, 14, ".")
    g.hline(47, 51, 12, "-")  # Safe drop grate!
    g.fill(2, 25, 63, 27, "#")
    g.fill(20, 21, 30, 22, "#")
    g.set(25, 20, "t")        # SporeTurret
    g.set(12, 24, "c")        # MossCrawler
    g.hline(34, 42, 22, "-")
    g.hline(44, 50, 18, "-")
    g.hline(36, 42, 16, "-")  # Clean climb back up to upper floor

    # Winding Butterfly Puzzle #2 (lower-right: cols 48..63, rows 17..24) -> Jade Marrow #2 (J)
    g.fill(48, 17, 63, 24, "#")
    g.fill(49, 18, 62, 23, ".")
    # Winding internal baffle walls inside the butterfly chamber!
    g.vline(53, 18, 20, "#")
    g.vline(57, 20, 23, "#")
    g.set(48, 18, "%")        # Vent entry
    g.set(60, 22, "D")        # Node tucked around the 2nd bend!
    g.vline(48, 21, 23, "B")  # Sealed B door opened by D!
    g.set(51, 22, "J")        # Jade Marrow #2

    # Hidden deep chasm alcove on lower-mid-left -> Jade Chest Y#3 (SharpShadow) behind spike hop
    g.fill(15, 25, 23, 25, ".")
    g.hline(15, 23, 26, "^")
    g.hline(17, 21, 23, "-")
    g.set(19, 22, "Y")        # Jade Chest #3 (SharpShadow)
    g.save("r3_lumen_ravine.txt")

    # =========================================================================
    # R4: 影翼祭坛 · SHADOWWING SHRINE (58x24 = 2.8 scr^2)
    # Entered from R3 lower-left: RootSentinel guards Ability #1 (AirDash)!
    # Post-AirDash upper return gauntlet -> R2 bottom + Dash-only alcove (K + Y#4)!
    # =========================================================================
    g = Grid(58, 24, "R4 影翼祭坛 (重甲卫兵守卫能力1[暗影冲刺] + 冲刺专属回环捷径回R2 + 冲刺密台K与Y[丝光速愈玉])")
    g.open_right(17, 20)    # -> R3 lower-left
    g.open_top(26, 31)      # -> R2 bottom (reachable via AirDash upper return!)

    g.fill(2, 21, 55, 23, "#")
    # Lower battle hall: RootSentinel guarding Altar #1 on far left
    g.fill(24, 17, 36, 18, "#")
    g.set(30, 16, "e")        # RootSentinel
    g.fill(4, 17, 13, 20, "#")
    g.set(8, 16, "1")         # ABILITY #1: AirDash!
    g.hline(16, 21, 19, "-")
    g.hline(14, 18, 21, "^")

    # Post-AirDash ascent & wide 8-tile dash-gap to upper vault (K + Y#4 QuickBind)
    g.hline(4, 10, 13, "-")
    g.hline(12, 18, 10, "-")
    g.hline(26, 33, 8, "-")   # 8-tile horizontal gap from col 18 -> requires AirDash!
    g.hline(26, 31, 5, "-")
    g.hline(39, 46, 8, "-")   # Dash right to treasure ledge!
    g.set(42, 7, "K")         # Skill Crystal #2
    g.fill(48, 5, 55, 11, "#")
    g.fill(49, 6, 54, 10, ".")
    g.hline(48, 48, 7, ".")   # Open doorway
    g.hline(48, 48, 8, ".")
    g.hline(48, 48, 9, ".")
    g.set(52, 9, "Y")         # Jade Chest #4 (QuickBind)
    g.save("r4_shadowwing_shrine.txt")

    # =========================================================================
    # R5: 菌菇竖井 · FUNGAL SHAFT (54x40 = 4.3 scr^2)
    # Giant vertical hub!
    #   - Right mid (rows 20..23) -> R1 left
    #   - Bottom (cols 22..27, safety grate!) -> R6 top
    #   - Top (cols 24..28) -> R8 left (STRICTLY GATED BY DOUBLE JUMP: 5-tile open jump!)
    #   - Right lower (rows 32..35, sealed by B!) -> R16 left (Abyssal Loop Shortcut!)
    #   - Left B-sealed secret -> G#2
    #   - Upper Butterfly Puzzle #3 -> J#3 (guarded by SporeTurret & Moth!)
    #   - High DoubleJump spire -> Y#5 (SkyDancer)
    # =========================================================================
    g = Grid(54, 40, "R5 菌菇竖井 (40格高巨型垂直枢纽: 灵泉S + 底部通R6 + 二段跳登顶通R8 + 下层裂墙通R16捷径 + 灵蝶谜题J#3 + 玉匣Y[凌空御风玉])")
    g.open_right(20, 23)    # -> R1 left (mid level: y=640..768)
    g.open_right(32, 35)    # -> R16 left (lower level: y=1024..1152, blocked by floor-to-ceiling B!)
    g.open_bottom(22, 27, safety_grate=True)  # -> R6 top
    g.open_top(24, 28)      # -> R8 left

    # Mid-level Shrine platform (rows 24)
    g.fill(36, 24, 51, 25, "#")
    g.set(42, 23, "S")        # Save Shrine #2

    # Seal lower-right exit to R16 with a 100% floor-to-ceiling B wall (cols 48, rows 32..35 bounded by solid above/below)
    g.fill(44, 30, 51, 31, "#")
    g.fill(44, 36, 51, 38, "#")
    g.vline(48, 32, 35, "B")  # Sealed B gate -> R16!

    # Lower shaft platforms (Stage 0 traversable downward to R6 & climbable back up via mushrooms!)
    g.fill(2, 36, 21, 39, "#")
    g.fill(28, 36, 51, 39, "#")
    g.fill(10, 32, 18, 33, "#")
    g.set(14, 31, "M")        # BounceMushroom
    g.fill(28, 31, 36, 32, "#")
    g.set(32, 30, "c")
    g.hline(20, 26, 28, "-")
    g.fill(8, 25, 16, 26, "#")
    g.set(12, 24, "M")
    g.hline(22, 32, 24, "-")
    g.set(27, 23, "t")

    # Left-side B-sealed secret chamber (cols 2..12, rows 18..22) -> G#2 (requires Ability #3!)
    g.fill(2, 17, 12, 23, "#")
    g.fill(3, 18, 11, 22, ".")
    g.vline(12, 18, 22, "B")  # 100% sealed B wall!
    g.set(6, 21, "G")         # Heart Shard #2
    g.hline(13, 19, 22, "-")

    # === DOUBLE JUMP VERTICAL GATE (row 20 -> row 15 = 5 tiles high in open wide cavern!) ===
    # No narrow chimney walls within 6 tiles -> IMPOSSIBLE with single jump (max 3), smooth with DoubleJump (max 6)!
    g.hline(22, 30, 15, "-")  # 5 tiles above row 20/24 — requires DoubleJump!
    g.set(18, 13, "m")        # GlowMoth patrolling upper shaft
    g.hline(12, 20, 11, "-")
    g.hline(24, 32, 8, "-")
    g.hline(23, 29, 4, "-")   # Clean access to top exit (cols 24..28 -> R8!)

    # High upper-left DoubleJump spire -> Jade Chest Y#5 (SkyDancer)
    g.fill(3, 7, 10, 8, "#")
    g.set(6, 6, "Y")          # Jade Chest #5 (SkyDancer)

    # Butterfly Puzzle #3 (Upper-right vertical fungal duct: cols 38..51, rows 6..15) -> J#3!
    g.fill(38, 6, 51, 15, "#")
    g.fill(39, 7, 50, 14, ".")
    g.hline(39, 47, 10, "#")  # Horizontal baffle splitting duct into upper/lower!
    g.set(38, 12, "%")        # Lower vent entry
    g.set(42, 8, "D")         # Node tucked in upper corner!
    g.vline(38, 7, 9, "B")    # Upper B exit opened by D!
    g.set(48, 8, "J")         # Jade Marrow #3
    g.hline(32, 37, 10, "-")  # Standing platform outside upper door
    g.set(35, 13, "m")        # Moth patrolling near butterfly perch!
    g.save("r5_fungal_shaft.txt")

    # =========================================================================
    # R6: 晶刺回廊 · CRYSTAL CORRIDOR (76x24 = 3.6 scr^2)
    # STRICT AIRDASH GATE: 8-tile wide crystal spike abyss (cols 22..29) blocks R7!
    # Also has upper DoubleJump+Dash crystal shelf (K#3) and bottom grate -> R15 Crystal Vault!
    # =========================================================================
    g = Grid(76, 24, "R6 晶刺回廊 (宽幅冲刺试炼长廊: 8格尖刺深渊严锁暗影冲刺 + 上层灵晶K + 底部通R15幽晶密窟)")
    g.open_top(6, 11)       # -> R5 bottom
    g.open_right(16, 19)    # -> R7 left
    g.open_bottom(50, 55, safety_grate=True)  # -> R15 top (past the AirDash gate!)

    g.fill(2, 20, 73, 23, "#")
    g.fill(50, 20, 55, 23, ".")
    g.hline(50, 55, 22, "-")  # Safe grate over R15 entrance!

    # West entry landing + ascent platforms back up to R5
    g.hline(6, 12, 16, "-")
    g.hline(6, 12, 12, "-")
    g.hline(6, 12, 8, "-")
    g.hline(6, 12, 4, "-")

    # === STRICT AIRDASH GATE #1 (cols 20..27 = 8-tile spike gorge, stand 19 -> land 28 = 9 tiles!) ===
    # Without AirDash, max horizontal jump is 6 tiles -> CANNOT CROSS!
    # With AirDash (10 tiles), player cleanly dashes across to R7 (DoubleJump)!
    g.fill(20, 20, 27, 20, ".")
    g.hline(20, 27, 21, "^")
    # Ceiling spikes above cols 20..27 at row 12 prevent high-arc cheese without AirDash
    g.fill(20, 2, 27, 10, "#")
    g.hline(20, 27, 11, "v")

    # Mid-corridor parkour: PogoBuds + CrystalStalker + SporeTurret
    g.fill(33, 20, 46, 20, ".")
    g.hline(33, 46, 21, "^")
    g.set(36, 18, "O")
    g.set(42, 18, "O")
    g.fill(47, 19, 57, 20, "#")
    g.fill(50, 19, 55, 20, ".")  # Open shaft over R15 grate
    g.set(31, 19, "k")           # CrystalStalker
    g.set(60, 19, "k")
    g.fill(62, 14, 68, 15, "#")
    g.set(65, 13, "t")           # SporeTurret

    # Upper dash+jump treasure canopy -> Skill Crystal K#3
    g.hline(40, 48, 11, "-")
    g.hline(52, 60, 8, "-")
    g.set(56, 7, "K")            # Skill Crystal #3
    g.hline(47, 50, 15, "-")
    g.save("r6_crystal_corridor.txt")

    # =========================================================================
    # R7: 溯光圣坛 · STARLIGHT ALTAR (58x24 = 2.8 scr^2)
    # Houses Ability #2 (DoubleJump) + Save Shrine #3 + High Canopy test (G#3 + Y#6 SoulCatcher)!
    # =========================================================================
    g = Grid(58, 24, "R7 溯光圣坛 (能力2[溯光二段跳]圣坛 + 晶域灵泉S + 二段跳高台考验取G#3与玉匣Y[灵魂涌动玉])")
    g.open_left(16, 19)     # -> R6 right

    g.fill(2, 20, 55, 23, "#")
    g.set(10, 19, "S")        # Save Shrine #3 (Crystal Wing rest point!)

    # Central elevated Altar #2 platform
    g.fill(24, 16, 34, 19, "#")
    g.hline(17, 22, 18, "-")
    g.set(29, 15, "2")        # ABILITY #2: DoubleJump!

    # Immediate DoubleJump vertical showcase (5-tile vertical steps!) -> G#3 & Jade Chest Y#6
    g.hline(38, 45, 11, "-")  # 5 tiles above row 16 -> DoubleJump test!
    g.fill(46, 7, 54, 8, "#")
    g.set(51, 6, "G")         # Heart Shard #3
    g.hline(26, 33, 7, "-")
    g.fill(6, 6, 16, 7, "#")
    g.set(10, 5, "Y")         # Jade Chest #6 (SoulCatcher)
    g.save("r7_starlight_altar.txt")

    # =========================================================================
    # R15: 幽晶密窟 · CRYSTAL VAULT (NEW! 56x26 = 2.9 scr^2)
    # Deep crystal challenge vault below R6: Dash + DoubleJump + PogoBud gauntlet
    # Houses Skill Crystal K#4 + Jade Chest Y#7 (FlowingSilk) + Crystal enemies!
    # =========================================================================
    g = Grid(56, 26, "R15 幽晶密窟 (新支线: 冲刺与花苞深窟试炼 · 藏流光灵玉Y与悟道灵晶K)")
    g.open_top(24, 29)      # -> R6 bottom

    g.fill(2, 23, 53, 25, "#")
    # Entry shaft with climb-out platforms
    g.hline(23, 30, 5, "-")
    g.hline(23, 30, 9, "-")
    g.hline(23, 30, 13, "-")
    g.hline(23, 30, 17, "-")
    g.hline(23, 30, 21, "-")

    # Left wing: PogoBud spike trial -> Skill Crystal K#4
    g.fill(4, 23, 20, 23, ".")
    g.hline(4, 20, 24, "^")
    g.set(17, 19, "O")
    g.set(11, 19, "O")
    g.fill(4, 15, 9, 16, "#")
    g.set(6, 14, "K")         # Skill Crystal #4
    g.set(14, 13, "m")

    # Right wing: RootSentinel + CrystalStalker arena -> Jade Chest Y#7 (FlowingSilk)
    g.fill(34, 18, 44, 19, "#")
    g.set(39, 17, "k")
    g.set(42, 22, "e")        # RootSentinel guarding vault
    g.fill(46, 12, 53, 13, "#")
    g.hline(36, 43, 14, "-")
    g.set(50, 11, "Y")        # Jade Chest #7 (FlowingSilk)
    g.save("r15_crystal_vault.txt")

    # =========================================================================
    # R8: 裂辉古殿 · SHATTER SANCTUM (64x24 = 3.0 scr^2)
    # Entered from R5 top (requires DoubleJump!): RootSentinel guards Ability #3!
    # Right exit to R1 top is 100% FLOOR-TO-CEILING SEALED BY B WALL!
    # Upper sanctuary holds K#5 + Y#8 (HedgehogJade)!
    # =========================================================================
    g = Grid(64, 24, "R8 裂辉古殿 (能力3[裂辉破印]圣殿 + 全封闭B裂墙通R1顶层 + 上层灵晶K与刺猬玉匣Y)")
    g.open_left(16, 19)     # -> R5 top
    g.open_right(16, 19)    # -> R1 top (STRICTLY SEALED by floor-to-ceiling B wall at col 56!)

    g.fill(2, 20, 61, 23, "#")
    # 100% SEALED floor-to-ceiling wall at col 56 separating Sanctum from right exit!
    g.fill(56, 2, 57, 15, "#")  # Solid masonry all the way to ceiling!
    g.fill(56, 16, 57, 19, "B") # Breakable B gate (zero gap above or below!)

    # Main Sanctum hall
    g.fill(18, 16, 28, 17, "#")
    g.set(23, 15, "e")        # RootSentinel
    g.set(36, 10, "m")        # GlowMoth
    g.fill(42, 16, 50, 19, "#")
    g.hline(34, 40, 18, "-")
    g.set(46, 15, "3")        # ABILITY #3: 裂辉破印 (Lumen Shatter!)

    # Upper Sanctum gallery -> Skill Crystal K#5 & Jade Chest Y#8 (HedgehogJade)
    g.hline(12, 20, 12, "-")
    g.hline(24, 34, 9, "-")
    g.set(29, 8, "K")         # Skill Crystal #5
    g.fill(40, 7, 50, 8, "#")
    g.set(46, 6, "Y")         # Jade Chest #8 (HedgehogJade)
    g.save("r8_shatter_sanctum.txt")

    # =========================================================================
    # R9: 深渊前厅 · ABYSS VESTIBULE (60x26 = 3.1 scr^2)
    # Below R1's FFFF golden seal! Shrine S, west B-gate -> R16 shortcut loop,
    # east 100% FLOOR-TO-CEILING SEALED B gate -> R10 Boss #1, upper K#6 + Y#9!
    # =========================================================================
    g = Grid(60, 26, "R9 深渊前厅 (深渊灵泉S + 西侧通R16回环捷径 + 东侧全封闭B裂墙通Boss1 + 上层K与定身玉匣Y)")
    g.open_top(26, 31)      # -> R1 bottom (FFFF)
    g.open_left(18, 21)     # -> R16 right
    g.open_right(18, 21)    # -> R10 left (100% floor-to-ceiling sealed B wall!)

    g.fill(2, 22, 57, 25, "#")
    # 100% SEALED east B-wall gate to Boss #1 (col 52..53, solid # from row 2..17, B from row 18..21!)
    g.fill(52, 2, 53, 17, "#")
    g.fill(52, 18, 53, 21, "B")

    # Save Shrine #4 on center dais
    g.fill(24, 18, 34, 19, "#")
    g.set(29, 17, "S")

    # Bounce Mushrooms & platforms to ascend cleanly back up to R1 top exit!
    g.set(16, 21, "M")
    g.set(42, 21, "M")
    g.hline(24, 34, 13, "-")
    g.hline(24, 34, 8, "-")
    g.hline(25, 32, 4, "-")

    # Upper Abyss alcoves -> Skill Crystal K#6 & Jade Chest Y#9 (StasisJade)
    g.fill(6, 11, 16, 12, "#")
    g.set(10, 10, "K")        # Skill Crystal #6
    g.fill(38, 10, 48, 11, "#")
    g.set(44, 9, "Y")         # Jade Chest #9 (StasisJade)
    g.set(40, 16, "k")
    g.save("r9_abyss_vestibule.txt")

    # =========================================================================
    # R16: 蚀脉回廊 · BLIGHTED SHORTCUT (NEW! 58x24 = 2.8 scr^2)
    # Atmospheric Abyss-Fungal loop linking R9 (east) <-> R5 (west)!
    # Spike-pogo chasm + K#7 + Jade Chest Y#10 (LastStand)!
    # =========================================================================
    g = Grid(58, 24, "R16 蚀脉回廊 (新捷径回廊: 连通深渊R9与菌菇竖井R5 · 含绝境破釜玉Y与悟道灵晶K)")
    g.open_left(16, 19)     # -> R5 lower-right (B-sealed from R5 side!)
    g.open_right(16, 19)    # -> R9 left

    g.fill(2, 20, 55, 23, "#")
    # Central Abyss spike chasm with PogoBuds & floating ruins
    g.fill(14, 20, 42, 20, ".")
    g.hline(14, 42, 21, "^")
    g.set(18, 16, "O")
    g.fill(24, 16, 32, 17, "#")
    g.set(28, 15, "k")
    g.set(37, 16, "O")

    # Upper cavern vault -> Skill Crystal K#7 & Jade Chest Y#10 (LastStand)
    g.hline(18, 24, 11, "-")
    g.fill(6, 8, 14, 9, "#")
    g.set(9, 7, "Y")          # Jade Chest #10 (LastStand)
    g.hline(34, 40, 11, "-")
    g.fill(44, 8, 52, 9, "#")
    g.set(48, 7, "K")         # Skill Crystal #7
    g.set(28, 9, "m")
    g.save("r16_blighted_shortcut.txt")

    # =========================================================================
    # R10: 根心圣殿 · HEART SANCTUARY (46x20 = 1.8 scr^2)
    # Compact, crisp Boss #1 (X: 蚀根圣甲) Arena! Defeat unlocks R11 + drops ShamanStone!
    # =========================================================================
    g = Grid(46, 20, "R10 根心圣殿 (Boss#1 蚀根圣甲竞技场 · 击败开启星桥R11并奖励苍白星玉!)")
    g.open_left(13, 16)     # -> R9 right
    g.open_right(13, 16)    # -> R11 left (sealed by !bossDefeated_)

    g.fill(2, 17, 43, 19, "#")
    g.set(9, 16, "P")
    g.set(33, 16, "X")        # BOSS #1: Blighthorn
    g.hline(8, 14, 11, "-")
    g.hline(31, 37, 11, "-")
    g.set(11, 7, "O")
    g.set(34, 7, "O")
    g.save("r10_heart_sanctuary.txt")

    # =========================================================================
    # R11: 星桥遗迹 · ASTRAL BRIDGE (80x26 = 4.1 scr^2)
    # Grand 2-tier Astral bridge!
    #   - Left -> R10 right
    #   - Top (cols 56..61) -> R12 bottom
    #   - Right -> R18 Starlight Observatory (breaks endgame single-line!)
    #   - Butterfly Puzzle #4 (dual-bend elevated duct -> J#4)
    #   - Upper sanctuary H#2 + high tower Y#11 (UnbreakableHeart) + K#8
    # =========================================================================
    g = Grid(80, 26, "R11 星桥遗迹 (宏阔星穹双层长桥: 晨露容器H#2 + 灵蝶终局谜题J#4 + 护心长生玉Y + 东通R18观星台)")
    g.open_left(18, 21)     # -> R10 right
    g.open_right(18, 21)    # -> R18 lower-left
    g.open_top(56, 61)      # -> R12 bottom

    g.fill(2, 22, 77, 25, "#")
    # Grand Astral Abyss PogoBud Bridge (cols 12..50)
    g.fill(12, 22, 50, 22, ".")
    g.hline(12, 50, 23, "^")
    g.set(16, 18, "O")
    g.hline(21, 26, 19, "-")
    g.set(31, 18, "O")
    g.hline(36, 41, 19, "-")
    g.set(46, 18, "O")

    # Mid-bridge elevated towers & enemies
    g.fill(52, 18, 62, 19, "#")
    g.set(57, 17, "t")
    g.hline(55, 62, 13, "-")
    g.hline(55, 62, 8, "-")
    g.hline(56, 61, 4, "-")   # Clean climb to R12 bottom!

    # Upper-left Astral Shrine Island -> MaxHP Vessel H#2 & Jade Chest Y#11 (UnbreakableHeart)
    g.hline(42, 48, 13, "-")
    g.set(36, 11, "O")
    g.fill(22, 10, 32, 11, "#")
    g.set(27, 9, "H")         # MaxHP Vessel #2
    g.hline(14, 19, 8, "-")
    g.fill(4, 6, 12, 7, "#")
    g.set(7, 5, "Y")          # Jade Chest #11 (UnbreakableHeart!)
    g.set(18, 12, "m")

    # Butterfly Puzzle #4 (Elevated dual-bend duct on east: cols 64..77, rows 7..15) -> J#4!
    g.fill(64, 7, 77, 15, "#")
    g.fill(65, 8, 76, 14, ".")
    g.vline(69, 8, 11, "#")   # Baffle 1
    g.vline(73, 11, 14, "#")  # Baffle 2
    g.set(64, 13, "%")        # Vent entry
    g.set(75, 9, "D")         # Far corner node
    g.vline(64, 8, 10, "B")   # Sealed upper B door opened by D!
    g.set(67, 9, "J")         # Jade Marrow #4
    g.hline(60, 63, 10, "-")  # Perch outside door

    # High east crystal ledge -> K#8
    g.hline(66, 74, 18, "-")
    g.set(72, 17, "K")        # Skill Crystal #8
    g.save("r11_astral_bridge.txt")

    # =========================================================================
    # R12: 苍白回响之厅 · HALL OF ECHOES (54x24 = 2.6 scr^2)
    # Endgame Astral Hub: Shrine S, bottom -> R11, left -> R17 Vault,
    # right -> R18 Observatory, top -> R13 Boss #2!
    # =========================================================================
    g = Grid(54, 24, "R12 苍白回响之厅 (星穹终局中枢: 灵泉S + 西通R17藏玉库 + 东连R18观星台 + 顶登R13织丝圣坛)")
    g.open_bottom(24, 29, safety_grate=True)  # -> R11 top
    g.open_left(16, 19)     # -> R17 right
    g.open_right(16, 19)    # -> R18 upper-left
    g.open_top(24, 29)      # -> R13 bottom

    g.fill(2, 20, 51, 23, "#")
    g.fill(24, 20, 29, 23, ".")
    g.hline(24, 29, 22, "-")  # Safe OneWay grate over R11!

    # Shrine & spawn on twin central platforms
    g.fill(14, 17, 22, 18, "#")
    g.set(18, 16, "P")
    g.fill(31, 17, 39, 18, "#")
    g.set(35, 16, "S")        # Save Shrine #5!

    # Symmetrical celestial tiers up to R13 Silkspire
    g.set(26, 19, "M")
    g.hline(12, 20, 12, "-")
    g.hline(33, 41, 12, "-")
    g.hline(22, 31, 8, "-")
    g.hline(24, 29, 4, "-")
    g.save("r12_hall_of_echoes.txt")

    # =========================================================================
    # R17: 星穹藏玉库 · ASTRAL JADE VAULT (NEW! 60x26 = 3.1 scr^2)
    # West of R12: High-skill PogoBud/Bash/Dash celestial trial -> ReviveBead (Y#12) + K#9!
    # =========================================================================
    g = Grid(60, 26, "R17 星穹藏玉库 (新支线: 星穹高难花苞与冲刺试炼 · 终极藏品替死玄珠玉Y与灵晶K)")
    g.open_right(18, 21)    # -> R12 left

    g.fill(2, 22, 57, 25, "#")
    # Grand starlit spike-pogo trial across the entire lower chamber
    g.fill(10, 22, 48, 22, ".")
    g.hline(10, 48, 23, "^")
    g.set(44, 18, "O")
    g.hline(36, 40, 17, "-")
    g.set(31, 16, "O")
    g.set(24, 15, "O")
    g.hline(16, 20, 16, "-")
    g.set(12, 15, "O")

    # West Vault dais guarded by RootSentinel + SporeTurret -> ReviveBead (Y#12)!
    g.fill(2, 14, 10, 21, "#")
    g.set(6, 13, "Y")         # Jade Chest #12 (ReviveBead — ultimate endgame treasure!)
    g.set(18, 15, "t")
    g.set(38, 16, "e")

    # Upper return skylight path -> Skill Crystal K#9
    g.hline(12, 18, 9, "-")
    g.hline(24, 34, 7, "-")
    g.set(29, 6, "K")         # Skill Crystal #9
    g.hline(42, 50, 10, "-")
    g.hline(48, 55, 15, "-")
    g.save("r17_astral_vault.txt")

    # =========================================================================
    # R18: 古神观星台 · STARLIGHT OBSERVATORY (NEW! 58x28 = 3.2 scr^2)
    # Circular endgame loop: East of R11 (lower-left) <-> East of R12 (upper-left)!
    # Houses MaxHP Vessel H#3 + Skill Crystal K#10!
    # =========================================================================
    g = Grid(58, 28, "R18 古神观星台 (新星穹回环: 连接R11与R12双层环路 · 藏晨露容器H#3与悟道灵晶K)")
    g.open_left(20, 23)     # Lower-left -> R11 right (y=640..768)
    g.open_left(8, 11)      # Upper-left -> R12 right (y=256..384)

    g.fill(2, 24, 55, 27, "#")
    # Spiral astral climb from lower R11 entry up to upper R12 shortcut!
    g.fill(16, 20, 28, 21, "#")
    g.set(22, 19, "e")        # RootSentinel
    g.fill(38, 19, 52, 20, "#")
    g.set(46, 18, "M")        # BounceMushroom
    g.hline(26, 36, 15, "-")
    g.set(31, 14, "m")
    g.fill(8, 12, 20, 13, "#")   # Upper-left landing directly aligned with R12 exit (rows 8..11)!
    g.hline(22, 28, 11, "-")

    # Observatory summit dome -> MaxHP Vessel H#3 & Skill Crystal K#10
    g.hline(34, 44, 10, "-")
    g.fill(46, 6, 55, 7, "#")
    g.set(51, 5, "H")         # MaxHP Vessel #3 (total base HP up to 8!)
    g.set(39, 9, "K")         # Skill Crystal #10 (exact 22nd Skill Point!)
    g.set(44, 13, "m")
    g.save("r18_star_observatory.txt")

    # =========================================================================
    # R13: 织丝圣坛 · SILKSPIRE (46x22 = 2.0 scr^2)
    # Boss #2 (V: 幽丝剑姬) duel arena + smooth central ascent platforms to R14!
    # =========================================================================
    g = Grid(46, 22, "R13 织丝圣坛 (Boss#2 幽丝剑姬决斗殿堂 · 击败开启R14并奖励吐纳汲血玉!)")
    g.open_bottom(20, 25, safety_grate=True)  # -> R12 top
    g.open_top(20, 25)                        # -> R14 bottom (sealed by !vesperaDefeated_)

    g.fill(2, 19, 43, 21, "#")
    g.fill(20, 19, 25, 21, ".")
    g.hline(20, 25, 20, "-")  # Safe grate over R12!

    g.set(10, 18, "P")
    g.set(34, 18, "V")        # BOSS #2: Vespera
    # Clean combat + post-victory ascent platforms (guaranteed reachable without infinite wall-climb!)
    g.hline(8, 14, 13, "-")
    g.hline(31, 37, 13, "-")
    g.hline(19, 26, 9, "-")
    g.set(12, 8, "O")
    g.set(33, 8, "O")
    g.hline(20, 25, 4, "-")   # Summit step directly beneath R14 entrance!
    g.save("r13_silkspire.txt")

    # =========================================================================
    # R14: 众神辉殿 · PANTHEON CROWN (48x22 = 2.1 scr^2)
    # True Boss #3 (R: 耀日古灵) celestial aerial arena!
    # =========================================================================
    g = Grid(48, 22, "R14 众神辉殿 (真结局Boss#3 耀日古灵悬浮空战神殿!)")
    g.open_bottom(21, 26, safety_grate=True)  # -> R13 top

    g.fill(2, 19, 45, 21, "#")
    g.fill(21, 19, 26, 21, ".")
    g.hline(21, 26, 20, "-")  # Safe grate over R13!

    g.set(23, 18, "P")
    g.set(23, 9, "R")         # TRUE BOSS #3: Solaria
    g.hline(10, 17, 15, "-")
    g.hline(30, 37, 15, "-")
    g.hline(20, 27, 12, "-")
    g.hline(8, 14, 8, "-")
    g.hline(33, 39, 8, "-")
    g.set(6, 12, "O")
    g.set(41, 12, "O")
    g.set(14, 5, "O")
    g.set(33, 5, "O")
    g.save("r14_pantheon_crown.txt")

    # =========================================================================
    # R_CLIFF: 试炼崖 · TRIAL CLIFF (50x22, zero spaces!)
    # =========================================================================
    g = Grid(50, 22, "试炼崖 (独立全解锁演武场: 灵泉S + 灵蝶风道%与阵眼D + 演武木桩T + 弹反机关灯L + 悬崖花苞O)")
    g.fill(2, 16, 36, 21, "#")
    g.fill(37, 20, 47, 21, "#")
    g.set(8, 15, "S")
    g.set(11, 15, "P")
    g.set(24, 15, "T")        # Indestructible Training Dummy
    g.fill(38, 14, 43, 15, "#")
    g.set(40, 13, "L")        # Practice Parry Turret
    g.hline(14, 21, 11, "-")
    g.hline(26, 33, 8, "-")
    g.hline(38, 45, 10, "-")
    g.set(40, 17, "O")
    g.set(44, 17, "O")
    g.set(38, 19, "M")
    g.set(42, 19, "M")
    g.set(46, 19, "M")
    # Butterfly test duct
    g.fill(4, 4, 14, 9, "#")
    g.fill(5, 5, 13, 8, ".")
    g.set(4, 5, "%")
    g.set(11, 5, "D")
    g.vline(4, 6, 8, "B")
    g.save("r_cliff_trial.txt")

    # =========================================================================
    # WORLD.TXT — 18 Story Rooms + Trial Cliff (Strict Bidirectional Exits!)
    # =========================================================================
    world_txt = """# 《萤渊》GLIMMERDEEP v0.0 — 18 立体探索房间 (~55 屏大世界) + 试炼崖演武场
# ROOM <id> <file> <biome> <mapX> <mapY> <mapW> <mapH> <Display Name>
# EXIT <fromEdge:left|right|top|bottom> <targetRoom> <targetEntryEdge> [minCoord maxCoord]

ROOM r1 r1_awakening_tree.txt forest 3 1 3 2 R1 醒光古树 · AWAKENING TREE
EXIT right r2 left
EXIT left r5 right
EXIT top r8 right
EXIT bottom r9 top

ROOM r2 r2_moss_hollow.txt forest 6 1 2 1 R2 苔径浅窟 · MOSS HOLLOW
EXIT left r1 right
EXIT right r3 left
EXIT bottom r4 top

ROOM r3 r3_lumen_ravine.txt forest 8 1 2 2 R3 荧光涧谷 · LUMEN RAVINE
EXIT left r2 right 0 460
EXIT left r4 right 461 9999

ROOM r4 r4_shadowwing_shrine.txt forest 6 2 2 1 R4 影翼祭坛 · SHADOWWING SHRINE
EXIT right r3 left
EXIT top r2 bottom

ROOM r5 r5_fungal_shaft.txt fungal 1 1 2 3 R5 菌菇竖井 · FUNGAL SHAFT
EXIT right r1 left 0 860
EXIT right r16 left 861 9999
EXIT bottom r6 top
EXIT top r8 left

ROOM r6 r6_crystal_corridor.txt crystal 1 4 3 1 R6 晶刺回廊 · CRYSTAL CORRIDOR
EXIT top r5 bottom
EXIT right r7 left
EXIT bottom r15 top

ROOM r7 r7_starlight_altar.txt crystal 4 4 2 1 R7 溯光圣坛 · STARLIGHT ALTAR
EXIT left r6 right

ROOM r15 r15_crystal_vault.txt crystal 1 5 3 1 R15 幽晶密窟 · CRYSTAL VAULT
EXIT top r6 bottom

ROOM r8 r8_shatter_sanctum.txt crystal 2 0 3 1 R8 裂辉古殿 · SHATTER SANCTUM
EXIT left r5 top
EXIT right r1 top

ROOM r9 r9_abyss_vestibule.txt abyss 5 3 2 1 R9 深渊前厅 · ABYSS VESTIBULE
EXIT top r1 bottom
EXIT left r16 right
EXIT right r10 left

ROOM r16 r16_blighted_shortcut.txt abyss 3 3 2 1 R16 蚀脉回廊 · BLIGHTED SHORTCUT
EXIT left r5 right
EXIT right r9 left

ROOM r10 r10_heart_sanctuary.txt abyss 7 3 2 1 R10 根心圣殿 · HEART SANCTUARY
EXIT left r9 right
EXIT right r11 left

ROOM r11 r11_astral_bridge.txt astral 9 3 5 1 R11 星桥遗迹 · ASTRAL BRIDGE
EXIT left r10 right
EXIT top r12 bottom
EXIT right r18 left

ROOM r12 r12_hall_of_echoes.txt astral 12 2 2 1 R12 苍白回响之厅 · HALL OF ECHOES
EXIT bottom r11 top
EXIT left r17 right
EXIT right r18 left
EXIT top r13 bottom

ROOM r17 r17_astral_vault.txt astral 10 2 2 1 R17 星穹藏玉库 · ASTRAL VAULT
EXIT right r12 left

ROOM r18 r18_star_observatory.txt astral 14 2 2 2 R18 古神观星台 · STAR OBSERVATORY
EXIT left r12 right 0 480
EXIT left r11 right 481 9999

ROOM r13 r13_silkspire.txt astral 12 1 2 1 R13 织丝圣坛 · SILKSPIRE
EXIT bottom r12 top
EXIT top r14 bottom

ROOM r14 r14_pantheon_crown.txt astral 11 0 4 1 R14 众神辉殿 · PANTHEON CROWN
EXIT bottom r13 top

ROOM r_cliff r_cliff_trial.txt astral -10 -10 1 1 试炼崖 · TRIAL CLIFF
"""
    (LEVELS_DIR / "world.txt").write_text(world_txt, encoding="utf-8")
    print("Generated 18 expanded Story Rooms + Trial Cliff + world.txt!")


if __name__ == "__main__":
    build_all()
