# 《萤渊》引擎地基封板与拓展契约（ENGINE CONTRACT V1.0）

> **定位**：本文档明确划分**已封板冻结的引擎核心**与**未来内容拓展的标准插槽**。  
> 之后新增技能、动画、精细化地图机制、小特效、敌人与 Boss 时，优先按下方标准配方在内容层扩展。
> **「封板」的准确含义（2026-12-28 校准）**：封板冻结的是**对外接口契约、存档/枚举格式与 RP6 手感语义**，不是绝对禁止修改这些目录的代码文件。若因新机制确需改动冻结表中的实现，必须保持接口与红线不变、同步修改 `level_tool.py`/自测并**完整跑通第三节全部门禁**。禁止借「扩展」改动 `SkillId`/`SfxId` 等已有枚举顺序、22 点灵诀总账或 §三 锁定红线。

---

## 一、已封板冻结的核心层（Frozen Engine Core — 勿轻易修改）

| 模块路径 | 职责边界 | 验证保障 |
|---|---|---|
| `app/src/main/cpp/engine/physics/` | `GlimmerPhysics` 轻量化 2D 物理引擎：AABB + 45° 斜坡（`/` `\`）+ 移动平台/碎裂桥/机关闸门（`MovingSolid`）+ 上升气流/传送带/水域/冰面（`ForceVolume`）+ 5px 顶角挤正 + DDA 射线检测 | 零 GL/Android 依赖；ARM64 自测套件 1 |
| `app/src/main/cpp/engine/core/` | `TimeController`（120Hz 固定步长与顿帧）、`EventBus`（领域事件总线）、`HitInstance` / `HitTag`（伤害/破盾/韧性契约） | ARM64 自测套件 2 |
| `app/src/main/cpp/engine/scene/` | `WorldFlagStore`（持久化开关/计数器）、`LeverSwitch`、`BattleArenaDef`、`CameraLockArea`、`UiOverlayState` | ARM64 自测套件 2/4/5 |
| `app/src/main/cpp/game/data/player_data.*` | 进度、灵印/灵诀/灵玉配置、22 点灵诀经济、灵泉测绘舆图、世界标志同步 | ARM64 自测套件 3 |
| `app/src/main/cpp/game/world/save_manager.*` | 3 独立存档槽、旧档无缝迁移、全局设置（`CFG_V2` + `CFG_DBG`）、三神连战纪录 | ARM64 自测套件 5 |
| `app/src/main/cpp/game/vfx/vfx_system.*` | 通用粒子、残影、冲击波、物理弹跳碎片、图集 VFX 爆发、飘字与屏幕震动 | 独立数据驱动，无需改渲染主循环 |
| `app/src/main/cpp/audio.*`、`renderer.*`、`camera.h`、`input.h`、`level.*`、`jni_bridge.cpp` | 音频合成（36 项 `SfxId` 顺序锁定）、GLES3 批渲染、丝滑镜头与锁镜、手柄输入、关卡加载与 JNI 桥 | 全量 `-Werror` 零警告 |

---

## 二、未来内容拓展标准配方（Zero-Core-Touch Extension Recipes）

### 1. 拓展新技能（Skill #19+）
1. 在 `entities.h` 的 `SkillId` 枚举追加条目（放在 `Count` 之前）。
2. 在 `game/data/content_registry.cpp` 的 `kSkillDefs[]` 追加 **1 行完整配置**（所属灵印、基础耗灵、基础伤害、冷却、破墙/破地标志、中文名与说明；战斗与灵泉 UI 自动同步，零重复表！）。
3. 在对应流派文件实现施放函数：
   - 织丝流：`game/combat/skills_silk.cpp`
   - 玄罡流：`game/combat/skills_aegis.cpp`
   - 星咏流：`game/combat/skills_astral.cpp`
4. 在 `game/combat/combat_pipeline.cpp` 的 `executeSkill()` `switch` 中挂载入口，并在 `game/render/hero_vfx_renderer.cpp` 补充专属视觉特效（如需要）。

### 2. 拓展新敌人（Enemy #8+）
1. 在 `entities.h` 的 `EnemyType` 枚举追加条目。
2. 在 `game/data/content_registry.cpp` 的 `kEnemySpecs[]` 追加 **1 行完整规格**（地图字符、碰撞宽高、Y 偏移、血量、韧性、护盾、无敌、贴地属性、碎裂碎片颜色）。
   - 加入后，**关卡 ASCII 字符、`@ARENA` 多波次竞技场生成与基础碰撞盒立即自动生效**！
3. 在 `game/enemies/enemy_system.cpp` 的 `updateEnemies()` 与 `renderEnemies()` 中添加专属 AI 与绘制分支。

### 3. 拓展新 Boss（Boss #4+）
1. 新建或扩展 `IBoss` 子类（参考 `boss.h` / `bosses_extra.h`），并在 `createBossForRoom()` 工厂函数中注册 `bossKind`。
2. 在 `game/data/content_registry.cpp` 的 `kBossSpecs[]` 追加 **1 行 Boss 规格**（`kind`、`id`、地图字符、击败 WorldFlag、奖励灵玉、灵诀点、击败横幅、连战序号）。
3. 在任意房间 `.txt` 使用 `@BOSS <id> <tileX> <tileY>`（或注册的字符）放置即可；击败判定、奖励发放、存盘与三神/多神连战全部自动驱动！

### 4. 地图精细化与新房间机关（纯数据驱动，0 行 C++）
在 `app/src/main/assets/levels/r*.txt` 中直接使用：
- **地形字符**：`#` 实心、` -` 单向平台、`/` `\` **45° 斜坡**、`^` `v` 尖刺、`B` 可破墙、`F` 可破地、`M` 弹跳菇、`O` 下劈花苞、`%` 灵风道、`D` 阵眼、`S` 灵泉。
- **动态机关指令**：
  - `@PLAT x1 y1 x2 y2 w h speed [oneway]`（往复移动平台/电梯）
  - `@CRUMBLE tx ty w`（踩踏碎裂桥）
  - `@GATE tx ty w h openDx openDy <flag>`（标志联动封印闸门）
  - `@UPDRAFT tx ty w h [strength]`（上升气流风柱）
  - `@CONVEYOR tx ty w h vx`（传送带）
  - `@WATER tx ty w h` / `@ICE tx ty w h`（水体浮力 / 低摩擦冰面）
  - `@LEVER tx ty <flag>`（丝之歌式攻击激活拉杆，可联动 `@GATE` 或 `world.txt` 的 `LOCK`）
  - `@ARENA tx ty w h <clearFlag> <wave1> [wave2 ...]`（锁房多波次竞技场，字符自动查 `kEnemySpecs`）
  - `@CAM_LOCK tx ty w h`（局部锁镜框）
  - `@HAZARD_SAFE tx ty`（显式安全落脚点）
  - `@LINK nodeCol nodeRow wallCol wallRow`（显式阵眼—裂墙绑定）
  - `@BOSS <idOrKind> tx ty`（放置任意已注册 Boss）
- 每次编辑关卡后务必运行：`python tools/level_tool.py --strict-gates`。
  - **该脚本已同步的规则**：网格完整性/出口对称、`LOCK` 像素区间与标志、同类型裂墙分组、灵蝶 `nodeLinks` 配对（540px 距离）、一次性 `@LEVER` 激活与 `@GATE` 开/闭矩形、以及会静默丢失的非法指令 lint（如 `@LINK` 指向非 `B`/`F` 导致 `gid=0` 丢弃、`@BOSS` 未知 ID）。
  - **该脚本做不到的事（必须真机试跳补验）**：BFS 跳跃仍采用**旧保守静态包络**（单跳 3 格、只支持双墙烟囱跳、不支持单墙连爬、不模拟飞针牵引），且 **不模拟 `@PLAT` 载人移动、`@UPDRAFT` 等力场物理、`@CRUMBLE` 时机与 `@ARENA` 波次战斗锁门**。所以 `--strict-gates` 绿 ≠ 新机关地图在掌机真实物理下能通或不能逃课。

### 5. 拓展角色动画与小特效（Animations & Micro-VFX）
- **角色新动画剪辑**：通过 `tools/build_yimu_atlases.py` 打包帧并生成 `yimu_anim_data.h`，在 `hero_anim.h` 注册状态过渡即可；保留单帧待机下摆飘动（`hemSway`）。
- **轻量小特效**：直接调用 `vfx_.spawnParticle / spawnBurst / spawnRing / spawnAfterimage / spawnDebris / spawnVfxBurst / addShake`，所有特效自动纳入 120Hz 生命周期管理与视口裁剪；复杂技能组合特效放入 `game/render/hero_vfx_renderer.cpp`。

### 6. 内置引擎开发者调试视图（Developer Debug Overlay）
- 默认**关闭**，在游戏内 **暂停 → 系统设置 → 画面显示 → 引擎调试视图** 可随时一键开关（持久化至 `CFG_DBG`，完全兼容旧设置文件）。
- 开启后实时渲染：主角/小怪/Boss 碰撞框与速度向量、45° 斜坡法线、移动平台轨迹与边界、力场体积、竞技场边界、锁镜框、拉杆判定、安全落脚点、主动斩击/飞针几何，以及左下角实时 `HSM` 状态与对象计数面板。

---

## 三、不可触碰的 RP6 红线（Locked Invariants）

1. **绝不 `adb uninstall`**，绝不清空 RP6 存档目录（`glimmerdeep_save_*.txt`、`glimmerdeep_settings.txt`）。
2. **手感锁定**：`R2` 冲刺接持续疾跑、丝线飞针空放滑行与精准离绳速度、81 帧亦木动画与待机下摆微动、九日 4×4 交错灵玉棋盘坐标、36 项 `SfxId` 枚举顺序、22 点灵诀经济、RP6 陀螺仪液体灵能球。
3. **封板验收门禁（已自动化，提交/合入 `main` 前必须全绿）**：
   - **零警告编译（已写进 CMake 构建）**：`CMakeLists.txt` 已对 `glimmerdeep` 目标设置 `target_compile_options(... PRIVATE -Wall -Wextra -Wunused -Werror)`，所以只要跑离线 `assembleDebug --offline`，**任何 C++ 警告都会直接报错中断构建**，不用手动另敲 clang 参数。新增独立 `.cpp` 文件请加入 `CMakeLists.txt` 的 `add_library(glimmerdeep SHARED ...)` 列表以受门禁保护。
   - **关卡静态与结构校验**：`python tools/level_tool.py --strict-gates` 全通过（并知晓上述物理模型边界）。
   - **ARM64 真机自测（一键脚本）**：游戏关闭的前提下执行 `python tools/run_engine_selftest.py`（`--help` 可看说明）。它会用 NDK clang++ 以 `-UNDEBUG -Wall -Wextra -Wunused -Werror` 编译 `tools/engine_selftest.cpp` 及依赖模块，推到 `/data/local/tmp` 独立运行 6 套件（物理/顿帧/EventBus/经济与测绘/HSM/存档迁移与注册表），退出码 0 且输出 `ALL 6 SUITES PASSED!` 为通过；跑前后校验游戏真实存档哈希不变并自动清理临时文件。**绝不使用 `adb install` 或 `adb uninstall` 来跑自测。**
   - **注意门禁覆盖范围**：以上三门禁保证「能编译、底层模块与数据契约不回归、静态结构无硬错误」，**不能替代**槽 3 沙盒里的新技能实战判定、新 Boss 行为和掌机物理试跳验收。
