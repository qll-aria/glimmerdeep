# 《萤渊》（GLIMMERDEEP）— RP6 专属轻量化类银河恶魔城

> **开发规范与红线请先读 → [`AI_HANDOFF.md`](./AI_HANDOFF.md)**  
> **引擎地基封板与拓展配方 → [`ENGINE_CONTRACT.md`](./ENGINE_CONTRACT.md)**  
> 内含已封板核心边界、新增技能/敌人/Boss/斜坡机关/动画特效的标准插槽、RP6 手感红线与存档安全规范。

专为 **Retroid Pocket 6**（骁龙 8 Gen 2 / 1080p 120Hz OLED / 原生手柄与硬件震动）打造的纯 **C++17 + OpenGL ES 3.0 + AAudio** 银河恶魔城与专属轻量化 2D 物理引擎 `GlimmerPhysics`。

## 核心架构（对标《空洞骑士：丝之歌》模块化分层）

- **轻量化专属 2D 物理引擎（`engine/physics/`）**：
  - 零 Android / OpenGL 依赖、120Hz 确定性固定步长。
  - 直接驱动**玩家与小怪（含击退/定身位移）**的 `moveAndCollide` 碰撞（蚀根圣甲与幽丝剑姬的 Boss 本体也经 `physics.moveAndCollide` 做碰撞，耀日古灵为悬浮自管轨迹），为**丝线飞针与投射物**提供连续 DDA 射线检测，每步驱动场景移动平台/闸门/碎裂桥（`stepDynamicSolids`）与竞技场光门外阻盒（`externalBlockers`）。原生支持 **45° 斜坡（`/` `\`）**、**移动平台/升降梯/机关闸门/碎裂桥（`@PLAT`/`@GATE`/`@CRUMBLE`）**、**力场体积（`@UPDRAFT`/`@CONVEYOR`/`@WATER`/`@ICE`）**、5px 顶角自动挤正、连续 DDA 射线检测与防穿透扫掠碰撞。
- **引擎内核与场景机制（`engine/core/`、`engine/scene/`）**：
  - `EventBus` 领域事件总线、`TimeController`（120Hz 固定步长与顿帧）、`HitInstance` 统一伤害与韧性破盾契约、`WorldFlagStore` 通用持久化开关与变量。
  - 原生支持丝之歌式 **攻击触发拉杆（`@LEVER`）**、**多波次锁房竞技场（`@ARENA`，激活时左右红光门具备真实物理碰撞，挡人/挡怪/挡飞针射线，清场自动解除）**、**镜头锁定区（`@CAM_LOCK`）**、**安全落脚点（`@HAZARD_SAFE`）** 与 **灵泉测绘舆图**（新探索房间回灵泉调息后绘入大地图）。
- **模块化游戏子系统（`game/`）**：
  - `PlayerData`（进度/三灵印/18 灵诀/16 灵玉/灵泉测绘/世界标志）、`SaveManager`（3 独立存档槽 + 100% 旧档无缝迁移）、`HeroState`（正式 8 态分层状态机）、`CombatState`（18 招灵诀与竞技场运行时）、`VfxSystem`（粒子/残影/冲击波/弹跳碎片/飘字/震屏）、多态 `IBoss` 接口。
- **完整玩法内容**：
  - **18 剧情房间（约 54 屏）立体大世界 + 独立「试炼崖」演武场** + **寻神者三神连战**。
  - **手绘「亦木」81 帧 / 28 动作剪辑状态机 + 16 项手绘火焰/金丝 VFX 图集**。
  - **灵泉调息台**（物理 `十字键↑` 独立开启）：灵印（3 脉） / 六芒星灵诀（18 招，6 选 3） / 九日 4×4 交错八角灵玉棋盘（16 枚，1–3 脉阶梯）。
  - **固定通用操作**：`R2` 点按暗影冲刺 / 长按持续疾跑、`B(任天堂 A)` 长按回血、`L2` 灵蝶探渊、`Select` 两级舆图与区域详图。

## 项目结构

- `app/src/main/cpp/` — **纯 C++17 模块化封板引擎与游戏代码**
  - `engine/physics/`：`physics_types.h`、`physics_world.h / .cpp`（`GlimmerPhysics` 2D 物理引擎，已封板）
  - `engine/core/`：`combat_types.h`、`event_bus.h`、`time_controller.h`（已封板）
  - `engine/scene/`：`scene_types.h`（已封板）
  - `game/data/`：`content_registry.h / .cpp`（灵印/灵诀/灵玉/敌人/Boss 单一数据源注册表）、`player_data.h / .cpp`
  - `game/hero/`：`hero_state.h`（8 态正式 HSM）
  - `game/combat/`：`combat_state.h`、`combat_pipeline.cpp`、`skills_silk.cpp`、`skills_aegis.cpp`、`skills_astral.cpp`
  - `game/enemies/`：`enemy_system.cpp`（按 `EnemySpec.behavior` 行为原型与 `EnemySpec.visual` 皮肤参数驱动的小怪物理、AI 与渲染，加常规新怪无需改此文件）
  - `game/render/`：`world_renderer.cpp`、`hero_vfx_renderer.cpp`、`hud_renderer.cpp`、`debug_overlay.cpp`（含内置开发者碰撞/状态调试视图）
  - `game/vfx/`：`vfx_system.h / .cpp`
  - `game/world/`：`save_manager.h / .cpp`
  - `boss.h / .cpp`、`bosses_extra.h / .cpp`：多态 `IBoss` 与三大 Boss（蚀根圣甲 · 幽丝剑姬 · 耀日古灵）
  - `game.h`、`game_core.cpp`、`game_save.cpp`、`game_player.cpp`：轻量协调层、存档流与主角控制
  - `ui_chrome.h`、`ui_chrome_data.h`、`ui_skill_preview.h`、`ui_menus.cpp`、`ui_shrine.cpp`、`ui_map.cpp`：UI 装饰库、标题/三存档/暂停设置、灵泉调息台与双级舆图
  - `renderer.h / .cpp`、`audio.h / .cpp`、`level.h / .cpp`、`camera.h`、`soul_vessel.h`、`input.h`、`hero_anim.h`、`yimu_anim_data.h`、`actor_sprites.h`、`entities.h`、`math_types.h`、`jni_bridge.cpp`、`platform_bridge.h`
- `app/src/main/assets/` — `levels/`（`world.txt` + 19 房间）、`textures/`（7 张精绘图集/主视觉）、`fonts/pixel_zh.ttf`
- `app/src/main/java/com/rp6/glimmerdeep/` — 极薄 Kotlin 壳（60/120Hz、沉浸全屏、RP6 手柄/陀螺仪/震动、纹理与文字解码）
- `tools/`
  - `engine_selftest.cpp`：ARM64 C++17 引擎与丝之歌架构自测套件（物理/顿帧/事件总线/经济与测绘/HSM/存档迁移）
  - `level_tool.py` + `physics_reach.py`：关卡完整性/出口对称/非法指令 lint 与**双标尺物理动作宏可达性仿真**（裸装 295/635/780 与掌机 400/700/900 两套物理参数，含单墙连跳、飞针全轨迹宏、灵蝶带碰撞飞行 hack、分组破墙、`LOCK`/拉杆/闸门）；`test_level_tool_sync.py` 为离线单元测试
  - `run_engine_selftest.py`：一键 NDK 交叉编译（`-UNDEBUG` 开断言 + `-Werror`）并在 RP6 `/data/local/tmp` 运行 6 套件自测的安全脚本（绝不装 APK、校验真实存档哈希不变、自动清理）
  - `build_world_v2.py`、`build_yimu_atlases.py`、`generate_icon_atlas.py`、`build_ui_chrome_atlas.py`、`build_title_keyart.py`：关卡与图集生成管线

## 常用开发命令（PowerShell）

```powershell
# 仅离线编译 Debug APK（推荐）
$env:JAVA_HOME = "C:\Users\26776\AppData\Local\Programs\corretto-jdk17\jdk17.0.21_1"
$env:ANDROID_HOME = "C:\Users\26776\AppData\Local\Android\Sdk"
$gradle = "C:\Users\26776\.gradle\wrapper\dists\gradle-8.9-bin\3656jfpew3efkpc25sobd9a90\gradle-8.9\bin\gradle.bat"
& $gradle assembleDebug --offline

# 严格关卡校验（双标尺零软锁与全收集硬门禁；加 --strict-order 可严查速通偷跑）
python tools\level_tool.py --strict-gates

# 离线关卡/物理仿真单元测试
python tools\test_level_tool_sync.py

# 一键 ARM64 真机引擎自测（需先关闭掌机上的游戏；不装 APK、不碰真实存档）
python tools\run_engine_selftest.py

# 覆盖安装到 RP6（绝不 adb uninstall，完整保留存档；装机前请确认用户没在游玩）
& "$env:ANDROID_HOME\platform-tools\adb.exe" install -r "D:\RP6\glimmerdeep\app\build\outputs\apk\debug\app-debug.apk"
```

> **自动门禁与版本管理**：`assembleDebug` 已通过 CMake 内置 `-Wall -Wextra -Wunused -Werror`（任何警告直接阻断编译）。项目自 2026-12-28 起使用 **Git** 管理（私有远端仓库：`https://github.com/qll-aria/glimmerdeep`，本地分支 `main`），干净封板基线标签为 **`v1.0-foundation-seal`**；多 AI 协作请先开独立分支再合入，共享热点文件（`game.h`、`entities.h`、`content_registry.cpp`、`combat_pipeline.cpp` 等）合并纪律见 `AI_HANDOFF.md` §1.8。切勿运行 `build_and_run.ps1` 打扰用户游玩（它会强停并重启游戏）。
