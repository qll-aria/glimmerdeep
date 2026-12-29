# 《萤渊》（Glimmerdeep）AI 接手开发与交接总纲

> **写给下一位接手本项目的 AI / 开发者。**
> **⚡ 2026-12-28 地基封板更新**：引擎底层已重构（见 **[`ENGINE_CONTRACT.md`](./ENGINE_CONTRACT.md)**）：`GlimmerPhysics`（含斜坡/移动平台/力场/闸门）、`EventBus`（成员 `events_`）、`TimeController`（`time_`）、`HitInstance`/`HitTag`、`WorldFlagStore`、`PlayerData`（含灵泉测绘 `mappedRooms`）、`SaveManager`、`VfxSystem`、8 态 `HeroState` HSM、统一内容注册表（`game/data/content_registry.*`）均已到位；原 `game_combat.cpp` / `game_render.cpp` 已拆分为 `game/combat/{combat_pipeline,skills_silk,skills_aegis,skills_astral}.cpp`、`game/enemies/enemy_system.cpp`、`game/render/{world_renderer,hero_vfx_renderer,hud_renderer,debug_overlay}.cpp`，下方 §1 全部 RP6 手感与审美红线已逐条对照重构后源码核实 100% 保留。
> **📌 状态校准（2026-12-28 A~D 引擎加固批后更新）**：原批次 B、批次 C 核心与「回灵泉刷新地图轮廓」均已实装；**双标尺物理动作宏 BFS（`physics_reach.py`）、竞技场红光门真实碰撞、小怪行为原型参数化、Boss 弹幕契约已落地**（见 §4.2、§4.3），切勿按旧计划重做。进地图扩房间前剩下要实测的前置项是「**挑檐防爬最小尺寸实测**」（见 §4.4 第 2 条）与「样板房槽 3 实玩」。
> 当前基线：**本地 Git 仓库** + 基线标签 **`v1.0-foundation-seal`**。行号随提交漂移，**定位请优先用函数名 / 常量名 / 特征代码串搜索**。
>
> **使用顺序**：先看 **§1 绝对红线**（违反任何一条都会被用户要求回滚）→ 看 **§1.8 多 AI 并行防冲突边界**（别把拆文件误当成完全独立模块）→ 再看 **§3 已完成对照** → 按 **§4 未做清单 / §5 推进计划** 派活。

## 1. 绝对红线（不可触碰，除非用户亲口明确要求改）

用户已经因为「AI 把审查报告里的手感项当 Bug 修」批评并回滚过多次。以下都是用户**明确满意、拍板保留或冻结**的内容：

### 1.1 丝线飞针（Clawline，丝之歌原作手感）
- **位置**：`app/src/main/cpp/game/combat/skills_silk.cpp` 的 `tryFireHarpoon` / `updateHarpoon`（含 `finishZip` lambda）、`game/hero/hero_state.h` 的 `HeroState::kHarpoonMaxDist = 248.0f`（`game.h` 有转发常量 `kHarpoonMaxDist`）。全部在 `namespace gd` 下。
- **必须保持**：
  - 伸针期空中悬停 `pVel_ = {dir * 55.0f, 0}`（不坠地、悬浮前进）；
  - **空放也拉人**：射中墙/灵苞/怪/Boss、到达房间边缘、**或飞到最大射程 248px**，一律进入 `Zipping` 顺丝牵引（速度 **1480**、上限 **0.24s**）；
  - 空针拉完出口速度 `{dir * 175, -45}`；钩怪/灵苞空翻 `{dir * 155, -445}`（刷新二段跳与空冲）；钩墙贴墙 `{0, 8}`；
  - CD 由 `game/data/content_registry.cpp` 的 `kSkillDefs` 表驱动（`getSkillBaseCooldown`，流光灵玉 `cdMult ×0.70`）、基础伤害 `2`、回灵 `18`（流光 `26`）；伸针期角色移动走 `physics_.moveAndCollide`，飞针段使用 `physics_.raycast` 做线段命中检测。重构后上述手感参数已逐条核对一致。
- **为什么**：这是用户赶路、横渡、跑酷的核心机制。审查报告 `P1-9` 把「空放白嫖位移」判为 Bug 并推荐「空放不拉人」——**该建议已被用户否决**。
- **基线保护**：原 `D:\RP6\glimmerdeep.zip` 已由用户于 2026-12-28 自行删除（当前磁盘上不存在）。现在的手感与封板基线由 **Git 标签 `v1.0-foundation-seal`** 保护——禁止 force 覆盖该标签或用 `git reset --hard` 清空工作区。

### 1.2 R2 瞬移 / 疾跑衔接（Dash + Sprint）
- **位置**：`game_player.cpp` 冲刺状态步进（`hero_.dashTimer` 结束块，注释 `LOCKED RP6 FEEL` 处）与 `stepHeroLocomotion` 的 `hero_.sprinting` 保持段（旧名 `sprinting_` 重构后为 `hero_.sprinting`）、`game_player.cpp` 的 `camIn.sprinting = hero_.sprinting`。
- **必须保持**：
  - 轻点 R2 横冲（白色羽翼扇形爆发 + Dash 剪辑，`dashDuration = 0.165s`）；
  - 地面或空中冲刺结束时只要按住 `R2 + 方向` 即开启 1.30× 疾跑 `hero_.sprinting`（注意当前代码疾跑以已解锁冲刺能力 `pd_.hasAirDash` 为前提，与 R2 冲刺能力绑定）；
  - `hero_.sprinting` **不加 `hero_.onGround` 限制**：一旦开启，跳离地面后只要继续按住 R2+方向就保持 1.30× 疾跑惯性/目标速度（`stepHeroLocomotion` 中 `else if (hero_.onGround) hero_.sprinting = true;` 原语义保留）；`camIn.sprinting = hero_.sprinting`。
- **为什么**：审查报告 `P0-3` 判为「空中无限高速滑翔 Bug」，用户实测后明确说改坏了、要求按原版恢复。**不要给空中疾跑加落地才触发或空中衰减限制。**

### 1.3 动画过渡时长、Idle 与图集
- **原版过场快照时长（用户拍板保留，审查 `P1-8` 的改时长建议已否决）**：`Land 0.13s / Turn 0.085s / RunStart 0.10s / RunStop 0.12s`；原 oneShot 打断名单；`hero_anim.h` 的 `movingNow = absVx > 16.0f`。
  - 保留的比例修正：Walk/Run 阈值按 `runRefSpeed` 比例 `0.46 / 0.39`（保证掌机 `runSpeed=400` 下慢走不误切跑步），这个**保留别删**。
  - 灵诀施法保留已修好的 `triggerCast` / `triggerSkillPose`（千丝穿刺/迅影连步/织影瞬华姿态），不影响 R2 与飞针。
- **Idle**：单帧定格 + 披风下摆顶点 `1.8px` 微摆（`game/render/hero_vfx_renderer.cpp` `renderPlayer` 中计算 `hemSway` 并传入 `renderer.cpp` `Renderer::drawYimuFrame` 的 `hemSway` 参数，下 34% 顶点偏移），不要改成多帧全身呼吸动画。
- **图集规模锁定**：`28` 个剪辑 / **`81` 帧** / **`16` 项 VFX**（枚举顺序与锚点已锁定，新增内容**只准往固定末尾追加，禁止中间插入导致枚举序号重排**）。
  - **单一数据源**：只改 `tools/build_yimu_atlases.py` 再重跑生成 `yimu_anim_data.h` 和 PNG；**绝不手工编辑 `yimu_anim_data.h`**（虽然它写着 DO NOT EDIT，但它就是主脚本的生成物）。
    - 运行需用含 `numpy + Pillow` 的 Python（推荐 `D:\Python_Interpreter\.venv\Scripts\python.exe`）。
    - 帧目录清单已收编在仓库内 `tools/yimu_catalog.json`（不再依赖任何 Gemini 会话临时目录）；QA 对比图输出到 `build/yimu_qa/`（已 gitignore，可用 `YIMU_QA_DIR` 覆盖）。
    - 原始皮肤包约 132MB（超过 GitHub 100MB 单文件限制）**不入库**：本机默认读 `D:\BaiduNetdiskDownload\RP6-皮肤转换\亦木皮肤-RP6.zip`，在其他电脑/AI 克隆仓库重跑图集时用环境变量 **`YIMU_MOD_ZIP`** 指向该 zip；找不到 zip 时游戏照常编译运行（用的是已生成提交进 Git 的 PNG/`.h`），**不重跑图集脚本就不会受影响**。
  - 图集生成已全部收口到唯一脚本 `tools/build_yimu_atlases.py`；历史旧文件 `tools/pack_yimu_harpoon_assets.py` 已不在工程 `tools/` 目录中，若在任何脚本里看到旧引用请改为直接调用 `build_yimu_atlases.py`。
  - 验收线：连续跑两次 `build_yimu_atlases.py`，生成的 `.h` 与 `.png` SHA256 完全一致，C++ 编译通过。

### 1.4 灵玉 4×4 棋盘交错布局（审美红线）
- **位置**：`ui_shrine.cpp` 棋盘绘制与光标移动处。
- **必须保持**：奇偶行交错 `kRowX0 = {118, 160, 118, 160}`、`colStep = 94`、`kRowY = {218, 286, 354, 422}`、原版斜向连线与上下换行时的错位逻辑。
- **为什么**：用户明确说「我之前就是要那种风格的交错感」。审查报告 `P2-1 #6` 的「改对齐 4×4 / 上下最近列吸附」**不适用，永远不要改成对齐网格**。

### 1.5 灵诀逻辑、数值与 22 点经济冻结
- 用户拍板：「现在灵诀逻辑问题不大」——**不改灵诀逻辑、不加新招、不改灵诀耗灵/冷却/伤害/判定盒/位移、不动 22 灵诀点总账**（世界供给 22 点 = 10 灵晶 `K` + 3 碎片 `G` + 3 祭坛各 1 + 3 Boss 各 2；解锁全 18 招花 18 点，余 4 点供 4 级淬炼）。
- **普攻回灵不要再去收敛**：`game_player.cpp` `performSlash` 中 `soulGain = (14 + pd_.heartShards * 3)`（吃 `SoulCatcher` 倍率）仍是当前定稿状态；审查 `P0-5` 的进一步改经济汇率建议**冻结不做**。普攻命中破墙调用 `breakTilesInRect` 的组规则改动也不得顺手改动灵诀伤害/耗灵/CD/判定盒。
- 灵诀后续**只准做表现层升级**，且必须先出电脑原型给用户看、确认后再装机（见 §4.5）。

### 1.6 Boss 受击 / 削韧架构（防止 Boss 被灵诀永久罚站）
- **位置**：`boss.h/.cpp`、`bosses_extra.h/.cpp` 的 `takeDamage(int dmg, bool parryStagger, ...)`、`game_core.cpp` 的 `Game::damageCurrentBoss`、`game/combat/combat_state.h` 的 `combat_.bossHitThrottle`（递减在 `combat_pipeline.cpp`）。
- **当前定稿规则（不要回退成旧的 Boss 类内 `hitThrottle_` 成员或 `heavyOrParry` 一刀切）**：
  - 只有 `parryStagger = true`（**仅限弹反 / Bash 反弹的投射物**，由 `Projectile.isReflected` 显式标记）或**削韧攒满**（`staggerAccum_` 达到阈值 24 / 28 / 32）才进入 `Staggered`；
  - 普通重型灵诀传 `parryStagger = false`，只累积削韧、不直接眩晕；
  - 共享短受击间隔 `combat_.bossHitThrottle`（重 `0.035s` / 轻 `0.055s`）在 `Game::damageCurrentBoss` 内控制；投射物走自身去重（非穿透命中即销毁、穿透自带 `hitCooldown`）与 `selfDedup` 语义，不吃也不设共享节流，保证多针齐射不丢伤害；
  - 千丝穿刺 3 丝 `delay` 错峰 `0.12 / 0.20 / 0.28s`。

### 1.7 工程与设备红线
1. **绝不卸载 App**：装机只准 `adb install -r <apk>`，**禁止 `adb uninstall`**（会清空全部正式存档）。
2. **绝不覆盖或「恢复」用户正式存档槽 1 / 2**：
   - 用户本人正在游玩槽 1 / 槽 2，会自己切灵印、开灵泉、保存退出。**槽 1 / 2 的 SHA256 随时会因为你接手前用户自己玩而合法变化！**
   - 历史上真实发生过：AI 发现槽 1 哈希变了以为是自己测试污染，diff 后确认是**用户自己进槽一切换织丝灵印（`curStyle` 变化、时长增加）保存的**。
   - 因此：**不要用旧备份或旧哈希去覆盖槽 1 / 2，也不要把「槽 1 哈希变了」直接当成 Bug 回滚。** 若测试中需要核对，先比对 `STATS`/`BROKEN`/`V5_PROG` 之外的差异并与用户确认。
3. **测试只用槽 3 沙盒**：正式槽 1/2 对测试脚本只读。把槽 1 复制到原本为空的 `files/glimmerdeep_save_3.txt` 做试玩/连招测试，测完删除槽 3，恢复 `files/` 原有文件列表。跨模式写档硬防线（`writeSaveFile` 开头拦截 `trialMode_ || pantheonActive_ || curRoomId_ == "r_cliff"`）不得破坏。
4. **用户接管立刻停手**：用户说「我来玩 / 你不用玩了」时，**立即停止一切按键/摇杆注入**，不要再截图轮询、不要 `force-stop` 或重启游戏（除非退出测试态必需），清理测试槽与临时文件，把游戏停在干净主菜单交还。
5. **用户玩游戏时不跑 `build_and_run.ps1`、不乱重启**：该脚本会先跑 `level_tool.py --strict-gates`（依赖 PATH 上有 `python`），然后 `adb install -r`、**`am force-stop` 并重启游戏**。只离线编译 APK 时直接跑 gradle（见 §2.2）；只跑引擎自测请用 `python tools/run_engine_selftest.py`（游戏开着时它会拒绝运行，绝不 force-stop）。
6. **音效枚举只准末尾追加**：`SfxId::MenuDeny` 已追加在 `audio.h` 的 `SfxId` 枚举**末尾**。**禁止在中间插入或重排旧 `SfxId` 序号**——Boss 代码里有回调按 `int` 传音效 ID。
7. **Git 仓库纪律（2026-12-28 起启用，替代手动 zip 快照）**：工程根已初始化本地 Git，封板基线标签 **`v1.0-foundation-seal`**（GitHub 远端仓库 `origin` 的关联信息见 `git remote -v`）。原 `D:\RP6\glimmerdeep.zip` 和 `D:\RP6\backups\` 已由用户删除，**不要再引用或试图读写它们**。
   - 开工前先 `git status` 确认工作区状态、`git log -1` 确认基线；功能改动**新建分支**（如 `feature/xxx`）做，不要多个 AI 同时在 `main` 上直接改同一批文件。
   - **严禁未经用户确认执行 `git reset --hard`、`git checkout -- <file>`、`git clean -fd` 或强推覆盖基线标签**——未提交改动可能就是用户或别的 AI 刚做的工作。
   - 提交前确认 `.gitignore` 生效，绝不把 `app/build/`、`app/.cxx/`、`*.o`、`local.properties`、APK 包提交进仓库。


### 1.8 多 AI 并行开发防冲突边界（实测代码结构结论）
当前源码的模块拆分是「**把同一个 `class Game` 的成员函数拆到十几个 `.cpp` 里写**」，并不是把 `Game` 拆成了互不共享状态的独立子对象：
- `game.h` 里 `class Game` 仍有约 **150 个成员函数声明、近 200 个成员项**，所有 `game_*.cpp`、`skills_*.cpp`、`combat_pipeline.cpp`、`enemy_system.cpp`、`world_renderer.cpp` 共享同一套私有字段（`hero_`、`pd_`、`combat_`、`room_`、`vfx_`、`physics_`、`time_` 等）。

**可以真正并行、互不撞文件的任务（分配独立分支仍最稳）**：
- 两个 AI 分别改**不同房间**的 `assets/levels/r*.txt`（前提是不共改 `world.txt`）。
- 纯表现层原型：如需新做 HTML 原型，在独立的新目录下新建（旧 `D:\RP6\prototypes\` 已由用户于 2026-12-29 确认全部删除，织丝/玄罡/星咏三套原型均已随实装退役）。
- 改同一个独立函数体内部、不改函数签名、不加新成员变量的局部修 bug（仍需 Git 分支 + 合并后重跑门禁）。

**必须串行，或用独立 Git 分支改完后由单一整合者合并的「共享热点文件」**：
| 共享文件 | 为什么会撞 |
|---|---|
| `game.h`、`game/hero/hero_state.h`、`game/combat/combat_state.h` | 新增任何 `Game::` 方法、HSM 状态或运行时字段都要改头文件 |
| `entities.h` | `SkillId` / `JadeId` / `EnemyType` 枚举在此（中间插入会重排全部序号，新增只准按契约追加到 `Count` 前） |
| `game/data/content_registry.cpp` | `kSkillDefs` / `kEnemySpecs` / `kBossSpecs` / 灵印灵玉表都在这一份表里 |
| `game/combat/combat_pipeline.cpp` | `executeSkill()` 大 `switch` 挂载点、`applyDamageModifiers`、`damageEnemy` 集中在此 |
| `game/enemies/enemy_system.cpp` | 仅当新增「全新 AI 行为原型」或「全新绘制皮肤」时才改；用现有 6 种原型加新怪只改 `entities.h`（枚举末尾加名）+ `content_registry.cpp`（1 行配置） |
| `app/src/main/assets/levels/world.txt` | 新增/删除房间、`EXIT`、`LOCK` 元数据共用此文件 |
| `CMakeLists.txt` | 新增独立 `.cpp` 源文件都要在这里登记（务必保留 `-Werror` 门禁行） |

> 举例：按 `ENGINE_CONTRACT.md` 加一个全新灵诀技能要同时碰 `entities.h` + `content_registry.cpp` + `skills_*.cpp` + `combat_pipeline.cpp` + `game.h`（声明）+ `hero_vfx_renderer.cpp`（表现）。所以「AI-A 加玄罡新招、AI-B 加星咏新招」**不能无协调直接并行改 main**，必须各开分支最后统一合并共享表与枚举。

---

## 2. 环境、编译、工具与掌机注入速查

### 2.1 目录与路径
- **工程根**：`D:\RP6\glimmerdeep`（包名 `com.rp6.glimmerdeep`，C++17 NDK + OpenGL ES 3.0，极薄 Kotlin 壳）。
- **C++ 源码**：`app/src/main/cpp/`；**关卡资源**：`app/src/main/assets/levels/`（`world.txt` + `r1`~`r18` + `r_cliff_trial.txt`）。
- **设备内文件**：`/data/data/com.rp6.glimmerdeep/files/` 下的 `glimmerdeep_save_1.txt`、`glimmerdeep_save_2.txt`（正式槽，勿碰）、`glimmerdeep_save_3.txt`（默认不存在，测试专用）、`glimmerdeep_settings.txt`。
- **掌机物理设置（勿改）**：`glimmerdeep_settings.txt` 为 `CFG_V2 400 700 1650 900 1.42 1 1 1 1 120 0 0`，即 `runSpeed=400, jumpVel=700, gravity=1650, dashSpeed=900, bloom=1.42`（`1.42` 是辉光不是物理参数）。用户喜欢这套设置，**不要重置为默认 295/635/780**。
- **工具链**：
  - `adb.exe`：`C:\Users\26776\AppData\Local\Android\Sdk\platform-tools\adb.exe`
  - JDK17：`C:\Users\26776\AppData\Local\Programs\corretto-jdk17\jdk17.0.21_1`
  - Gradle 8.9：`C:\Users\26776\.gradle\wrapper\dists\gradle-8.9-bin\3656jfpew3efkpc25sobd9a90\gradle-8.9\bin\gradle.bat`（离线 `--offline`）
  - 带 `numpy + cv2 5.0 + imageio-ffmpeg 7.1` 的 Python：`D:\Python_Interpreter\.venv\Scripts\python.exe`（处理视频/图集/复杂仿真用它；跑 `tools/level_tool.py` 用普通 `python` 即可）。
  - Git Bash 调 adb 先 `export MSYS_NO_PATHCONV=1`；`adb pull` 本地目标路径用 Windows 格式（`cygpath -w`）或注意重定向路径；读设备文件校验用 `adb exec-out`（避免 PTY 把 `\n` 转成 `\r\n` 污染哈希）。

### 2.2 安全离线编译 + 保留存档安装（推荐流程）
在 **PowerShell** 中执行（约 4~10 秒编完）：
```powershell
$env:JAVA_HOME = "C:\Users\26776\AppData\Local\Programs\corretto-jdk17\jdk17.0.21_1"
$env:ANDROID_HOME = "C:\Users\26776\AppData\Local\Android\Sdk"
$gradle = "C:\Users\26776\.gradle\wrapper\dists\gradle-8.9-bin\3656jfpew3efkpc25sobd9a90\gradle-8.9\bin\gradle.bat"
Set-Location D:\RP6\glimmerdeep
& $gradle assembleDebug --offline
# 确认用户当前没在掌机上玩、且同意装机后再执行：
& "$env:ANDROID_HOME\platform-tools\adb.exe" install -r "D:\RP6\glimmerdeep\app\build\outputs\apk\debug\app-debug.apk"
```
关卡只读体检（不会改文件）：
```bash
python D:/RP6/glimmerdeep/tools/level_tool.py --strict-gates
```
一键 ARM64 真机引擎自测（**不装 APK、不重启/强停游戏、不碰游戏真实存档**）：
```bash
python D:/RP6/glimmerdeep/tools/run_engine_selftest.py
```
- 离线编译现在已内置零警告门禁：`CMakeLists.txt` 对 `glimmerdeep` 目标强制 `-Wall -Wextra -Wunused -Werror`（删警告=构建直接失败）。
- 自测脚本要求：掌机已通过 `adb` 连接、游戏进程未在运行（开着会拒绝运行，提示先关游戏）。自动交叉编译 `tools/engine_selftest.cpp`（强制 `-UNDEBUG` 开启断言、`-Werror`），推独立二进制到 `/data/local/tmp` 运行 6 套件，跑前后核对 `run-as` 读到的真实游戏存档哈希不变，并在 `finally` 里清理自己的临时二进制与测试存档目录。
> **门禁边界（别误信绿灯）**：`level_tool.py --strict-gates` 已升级为**双标尺物理动作宏仿真**（见 §4.3），硬查裸装基线与掌机手感两套物理下的**零软锁与终局 100% 房间/收集可达**，并真实模拟灵蝶碰撞飞行、分组破墙、拉杆闸门、`LOCK` 区间与非法指令 lint。边界：速通顺序偷跑默认作为 `SEQUENCE-BREAK NOTE` 提示（需封死时加 `--strict-order` 硬查）；`@ARENA` 战斗难度、下劈尖刺/借怪微操、`@CRUMBLE` 精确帧时机、掌机疾跑 R2 1.30× 峰值极限不在离线模型内；自测套件测底层模块与契约断言，不测 Boss 战完整实战。**新地图/新机关上线前仍必须槽 3 真机试玩验证。**

### 2.3 RP6 掌机自动化注入要点（实测踩坑总结）
- **键位（当前掌机为 Nintendo 布局）**：Jump B = `97`、Slash Y = `100`、Skill1 X = `99`、Heal A = `96`、L1 = `102`、R1 = `103`、Start = `108`、Select = `109`。
- **跳跃别用瞬点测高度**：`input keyevent 97` 是瞬按瞬松，会触发跳跃截断 `jumpCutMult = 0.46` 变短跳。测满跳或持续动作请用 `/dev/input/event7` `sendevent` 按住键位/轴，到位后松开。
- **摇杆与 R2 注入（写一次保持，发 0 松开，末尾务必 `SYN_REPORT`）**：
  - 左摇杆 X：`sendevent /dev/input/event7 3 0 <±32000>`；Y：code `1`（负值向上）；松开发 `0`，再发 `sendevent /dev/input/event7 0 0 0`。
  - 长按 R2：用扳机模拟轴 `ABS_GAS`（type `3` code `9`，按下值 `32767`、松开发 `0`）。不要用 `sendevent` 发 `BTN_DPAD`（会被 InputReader 转成 HAT）。
- **抓瞬时动作帧**：单张 `screencap` 耗时约 0.25s，连按连抓必错位。正确做法：**每次独立放一次招**，在设备同一条 shell 里执行 `...放招...; sleep <目标秒>; screencap -p /data/local/tmp/x.png` 再 pull 到电脑。
- **防黑屏**：掌机休眠会截出全黑图。测试前可 `input keyevent 224` 唤醒，并**记下原 `screen_off_timeout`** 后临时调大，**测试结束恢复原超时**。
- **灵泉交互**：开启距离 `< 72px` 且角色要站在灵泉光柱上，自动寻路去灵泉前先用截图肉眼确认站位，别盲按 `↑`。
- **灵泉内按键语义**：星轮页 `X(99)` 直绑槽 0、`Y/Slash(100)` 直绑槽 1；灵印 Tab0 `X(99)`（任天堂 X / Xbox Y，`Action::Skill1`）是淬炼快捷键（带 2.5s 二次确认）。
- **关卡字符避坑**：小怪字符是**小写 `c`（GlowMoth）/`m`（MossCrawler）/`t`（SporeTurret）/`k`（RootSentinel）/`e`（CrystalStalker）**，练习木桩大写 `T`、练习炮台 `L`；**大写 `M` 是弹跳蘑菇，不是怪！**

---

## 3. 已经完成了什么（截至 2026-12-28 重构封板核查）

### 3.1 整体概览
1. **角色审查报告「二、问题清单精华」已全部修复并实机回归**（外加顺手修好了几条原本列在后面的项，见 §3.2 对照表）。
2. **第 1 批「开荒前小尾巴 + 位移包络基准」已完成**（三神连战边界、灵印 Tab0 防误淬炼、灵能球防加速度尖峰、双标尺位移基准参数已收编至 §4.4）。
3. **灵玉棋盘交错风格已逐字节还原**（中途误改对齐已撤销并装机确认）。
4. **织丝灵印 6 招战斗表现层已按用户确认的 HTML 原型装进游戏**，且**灵泉调息台「灵诀」页（灵泉星轮/演武观想）6 招实时预览已同步成与实战一致**（含 18:28 补齐的织影瞬华左向刀弧对称镜像与丝线飞针预览微光丝星）。
5. **HUD 小地图与区域详图去剧透已全部对齐**（18:28 补修 `renderLocalMinimap` 漏隐藏未破 `B`/`F` 与宝物/祭坛闪点的问题）。
6. **2026-12-28 重构封板与主线前置落地（已在当前代码核实）**：
   - 接入 `GlimmerPhysics`（`engine/physics/physics_world.*`）：玩家 `moveAndCollidePlayer` 与小怪 `moveEnemyBody`（含击退/定身沉降）已走 `physics_.moveAndCollide`；飞针/投射物用 `physics_.raycast`；动态移动平台/闸门/碎裂桥由 `physics_.stepDynamicSolids` 每步驱动。三大 Boss 自主移动仍在各自 `IBoss` 类内（未走 `physics_.moveAndCollide`）。
   - `HeroState` 8 态正式 HSM、拆分的 `skills_silk/aegis/astral.cpp`、`combat_pipeline.cpp`、统一 `content_registry`（灵印/18 灵诀/16 灵玉/7 小怪/3 Boss）、`EventBus`（`events_`）、`TimeController`（`time_`）。
   - **批次 B 已在 C++ 端落地**（详见 §4.1），**批次 C 核心已落地**（详见 §4.2），**灵泉测绘大地图已落地**（详见 §4.4 第 1 条）。
   - 内置「引擎调试视图」：游戏内 暂停 → 系统设置 → 画面显示 → 引擎调试视图（持久化在设置 `CFG_DBG` 行），可画碰撞框/法线/力场/HSM 状态面板。

### 3.2 历史审查报告（原 `review_report_character_2026-12-27.md`，原文件已移出磁盘）逐条真伪对照表
**重要警告**：那份审查报告写于 **12-27 下午修复前**（目前该 `.md` 原文件已不在 `D:\RP6\` 磁盘上，以下逐条对照表即基于当前磁盘源码的完整真伪结论）。不要再把下面标「已修」或「红线保留」的项重改一遍：

| 报告编号 | 问题摘要 | 当前真实状态与位置锚点 |
|---|---|---|
| **P0-1** | 图集主脚本与飞针补丁脚本脱钩、重跑必炸 | ✅ **已修**。`build_yimu_atlases.py` 已合并 `HarpoonThrow(26)`、`HarpoonZip(27)`、5 个新 VFX、`Walk = 8.8fps`（28 剪辑 81 帧）；旧 `pack_yimu_harpoon_assets.py` 已不在 `tools/` 目录，生成只认 `build_yimu_atlases.py`；连跑两次哈希一致。 |
| **P0-2** | OriBash + 流光无限刷蓝 | ✅ **已修**。起飞 0 回灵；命中回灵有 **1.2s 窗口**只回 `3`（流光 `5`），花苞 `0`；穿透光波流光回灵每颗弹上限 `4`，哨卫弹预置 `refundGiven=4` 不刷蓝。 |
| **P0-3** | 空中按住 R2 保持 1.3× 疾跑 | 🔒 **红线保留（用户拍板）**。已从原版还原，**不许加 `onGround_` 限制**（见 §1.2）。 |
| **P0-4** | 千丝 3 丝同帧被节流吞成 1 伤；重灵诀绕过节流 | ✅ **已修**。3 丝错峰 `0.12/0.20/0.28`；Boss `takeDamage(dmg, parryStagger, ...)` 削韧架构 + `bossHitThrottle_` + 投射物 `selfDedup`（见 §1.6）。 |
| **P0-5** | 灵诀伤害倒挂、光柱单矩形、星落不追踪、镇岳射程短、贴符突进远、千丝不破盾 | ✅ **数值与机制已表驱动修正**：`entities.h::getSkillBaseHitDamage` 统一 18 招基础伤害表（如裂辉重击地面 8/空中 10、镇岳 13、光波 10、光柱每跳 4×3、哨卫每 0.5s 一发 2、陨星每颗 4×5 且**追踪锁定当前位置**、千丝 `pathBox` 瞬移路径已破盾）；镇岳飞行已改 `0.55s × 600px/s ≈ 330px`（原 `game_combat.cpp` 已拆分至 `game/combat/` 下，按镇岳函数名搜）；贴符突进已缩到 `36px`（`castTalismanBlast`）。**⚠️ 但普攻回灵 `14+heartShards_*3` 按用户拍板保持不动，经济汇率不再调（见 §1.5）**。 |
| **P1-1** | Walk/Run 写死 136 阈值在掌机 400 跑速下误切跑步 | ✅ **已修**（比例 `runRefSpeed` 0.46/0.39）；`movingNow absVx>16` 按用户要求保留原版。 |
| **P1-2** | 苍白星玉范围/伤害加成漏加 | ✅ **已修**。`soulSkillBonus` 对所有耗灵 >0 灵诀统一每次伤害 `+2`，`skillRangeScale() = 1.35` 覆盖全部 15 个耗灵技能范围，`evaluateSkillSynergy` 按 `getSkillBaseSoulCost > 0` 判定。 |
| **P1-3** | SkyDancer 玉把「玩家在空中」当空中攻击加成所有飞行物 | ✅ **已修**。`aerialMelee` 参数只在 `performSlash` 传 `!onGround_`，`damageEnemy(..., bool aerialMelee)` 显式接收；飞针/下劈命中后的移速走 `skySpeedTimer_`。 |
| **P1-4** | LastStand 1 伤变 2 伤与文案不符 | ✅ **已按对齐文案方式闭环**：文案写为「+50%（保底+1）」（`ui_shrine.cpp:114`）。 |
| **P1-5** | 刺猬玉三分支乱跳数字/假掉血；靠 `damage>=6` 猜反弹弹 | ✅ **已修（摘要曾漏记，代码已核实）**。`Projectile.isReflected` 显式字段只在弹反和 OriBash 置 true；刺猬玉统一为「弹反成功对被弹目标额外 +3 内伤」，走 `addBossInternalStacks` / `damageEnemy(..., 0, ..., 3)` 紫字 `IN+N`（不直接扣血、不弹假伤害数字），弹幕按 `proj->ownerId`（`>0` 对应 `Enemy::id`，`-1` Boss）追溯射手。 |
| **P1-6** | 命名混用、裂地锤伤害文案错、能力弹窗漏写灵诀点+1、破墙前置没写 | ✅ **已修**。能力 3 统一「裂辉破印」、灵诀统一「裂辉重击」（`ui_shrine.cpp:77` 写「地面8伤 / 空中10伤，均+1内伤破盾」）；能力 1/2 弹窗补了 `（灵诀点 +1）`；灵诀详情卡底部显示破 B / 碎 F 前置状态（y≈446，注意别挤压重叠 390/406/427 三行）。 |
| **P1-7** | 灵泉预览与实战动作/数量不符 | ✅ **大部分已修**。织丝 5 招预览已完全重做为实战手绘表现并与实战共享 `hero_anim.h` 纯函数；裂辉重击预览已改为「地面 + 空中」双形态分半展示（`ui_skill_preview.h:532`）；星落天穹预览已画 **5 颗**（`:691`）。**仅余极小项**：金刚罡盾预览仍用 `YimuClipId::Parry` 举盾动作而实战施法起手是 `CastSkill`（`:586`），属于表现偏好，点单玄罡灵印时再看，**别单独擅改**。 |
| **P1-8** | `Land`/`Turn`/`RunStart` 快照时长截断剪辑 | 🔒 **红线保留（用户拍板）**。时长 `0.13 / 0.085 / 0.10 / 0.12` 不改（见 §1.3）。灵诀 `triggerCast` 超时定格已通过 `triggerCast`/`triggerSkillPose` 处理。 |
| **P1-9** | 空放飞针拉人白嫖位移 | 🔒 **红线保留（用户拍板）**。这是丝之歌 Clawline 核心赶路手感（见 §1.1）。 |
| **P1-10** | 区域详图/小地图高亮未破 B/F、闪点标全部宝物坐标 | ✅ **已修（详图 + HUD 小地图全闭合）**。`ui_map.cpp` 的 `renderRoomDetailMap` 与 `renderLocalMinimap` 均已将未破 `B`/`F` 画成与普通 `Solid` 同色、且不再绘制未捡宝物/祭坛闪点；区域详图右上角只显示紧凑汇总 `本房秘宝 N/M`（`remItems` 逻辑）。 |
| **P1-11** | 星落 4/5 颗、光柱单跳、镇岳 88px、贴符 84px 等 | ✅ **已修**（详见上方 P0-5 / P1-7 行，均已落地）。 |
| **P1-12** | 流光穿透多怪净赚蓝、吐纳 AOE 一次叠满且满血清零、定身玉 1 脉超模、内伤只叠不爆 | ✅ **已修**。流光穿透每颗弹回灵上限 4；吐纳 50ms 去重且满血保留满层计数；定身玉改 **2 脉**（两份正式存档当时均未装备它）；内伤满 `maxInternalCap()`（定身玉 20 / 默认 14）自动全部爆发为真实扣血（金 `N!`）。 |
| **P1-13** | 敌人命中 `uint32_t` 掩码 `ei < 32` 上限 | ✅ **已修（摘要曾漏记，代码已核实）**。`Projectile` 改用 `std::vector<int> hitEnemyIds` 存 `e.id`（`mountainHitEnemyIds_` 同理），不再按数组下标位掩码；非穿透投射物对小怪也有 `hitCooldown` 保护。**扩怪超过 32 只不会再触发该雷（但单房也别无脑堆 33 只，注意性能和体验）**。 |
| **P2-1** | 存档滑条被卡片盖、L/R 假提示、菜单失败用 Hurt 音效、HUD 只有英文缩写、Tab0 误淬炼、棋盘跳半格 | ✅ **前 5 项已修**（滑条移到循环后画；主菜单支持 `TabLeft/TabRight` 即 L1/R1；`SfxId::MenuDeny` 末尾追加并替换全部菜单拒绝 Hurt；HUD 用 `drawAtlasIcon` 画 18 灵诀图标 + 冷却暗罩秒数 + 灵能不足变蓝与单槽红闪 `slotDenyFlash_`/`skillSoulFailFlash_` + 回血失败文案独立；Tab0 A 只启封/切换、淬炼改独立 `Skill1` 键 + `refineConfirmTimer_` 2.5s 二次确认）。**第 6 项棋盘交错为 🔒 红线保留**。 |
| **P2-2** | 试炼底子随读档浮动、Pantheon 主菜单进连战死回 R12、tryUnlockSkill 不查灵印、试炼 respawn 不刷替死珠 | ✅ **已修**。`startTrialCliff` 固定 `heartShards_=0, spiritRefines_=0` 且退出清回；`PantheonSnapshot.fromTitle` + `startPantheonRush(bool fromTitle=false)` 优先用 `activeSlot_` 全通档，主菜单进的连战死/退直接回主菜单（暂停项显示「退出连战回主菜单」，不写档）；`tryUnlockSkill` 加灵印解锁与 `Count` 前置校验；`respawnAtShrine` 开头统一 `reviveAvailable_ = true`（`game_core.cpp:637`）。 |
| **P2-2 #5** | Legacy V1 古董存档迁移丢灵晶点 / V4 空槽 18 映射 | ⚠️ **未动（低优先级）**。掌机正式存档均为 `WORLD_V2` + `V5_PROG` + `V6_EXTRA` 新格式，完全不受影响。除非用户要对外分发兼容老古董档，否则不用碰。 |
| **P2-3 #1/#2** | J/H/G 顺序 UID 一挪就错位、maxHp 无上限、roomJadeReward 默认发风步玉 | ✅ **已修**。`J/H/G/Y/K` 统一坐标 UID `collectibleCoordUid`（`level.cpp:126`，格式 `<room>_<tag>_<c>_<r>`，tag 为 `marrow/hp/shard/jade/sp`），`migrateCollectedUidsToCoords` 在 `loadSaveFile` 时把旧序号一对一换为坐标键；`roomJadeReward`（`level.cpp:108`）未映射返回 `JadeId::Count`（未映射或重复获得的 Y 匣转化为生命灵能全满，不送灵诀点）；`maxHp_` 上限 `12`（`sanitizeProgressionAndBuild` 钳制）。 |
| **P2-3 #3** | 裂墙 flood-fill 无边界、灵蝶 720px 盲破兜底、r10/r13 门锁硬编码 | ✅ **C++ 侧已修（2026-12-28 核实）**：裂墙按同类型四邻连通 `breakableGroupIds` 整组破坏（`breakTileGroup`/`breakTilesInRect` 只破命中 `gid` 去重）；灵蝶 `D` 按 `room_.nodeLinks` 配对墙组（显式 `@LINK` 或默认 `±15×±8` 格内的 `B` 组），720px 盲破兜底已删；门锁改 `world.txt` 的 `LOCK <dir> <flag> [color] [min max]` + `Game::isExitLocked`，`game_core.cpp`/`world_renderer.cpp` 已无 `r10/r13` 硬编码，`level_tool.py` 也读 `LOCK` 与 `nodeLinks`（仅 BFS 跳跃物理仍是旧保守模型，见 §4.3）。 |
| **P3** | QuickSlash/长芒文案、LastStand 文案、星落数量、`storyRoomCount` 硬编码 18、「★ 全清」常显、线索方位词 | ✅ QuickSlash（间隔缩短 35%）/长芒（攻击判定范围 +30% 弹跳不变）/LastStand 文案均已改准。**后续已补做**：`storyRoomCount()` 去硬编码 18 与「★ 全清」条件显示也已完成（`level.cpp` `storyRoomCount()` 遍历非 `r_cliff` 统计，`ui_map.cpp`/`ui_menus.cpp` 统一调用，`ui_map.cpp` 仅 `mappedCnt >= totalRooms` 显示全清）。**仅余**两条灵玉线索方位词小瑕疵（见 §4.6）。 |
| **报告第三节** | 灵能球瞬移/切房加速度尖峰抽风；Kotlin 传感器后台注销 | ✅ **已修 / 已确认正常**。`soul_vessel.h` `stepFixed` 忽略单帧 `|dvx|>=1100` 或 `|dvy|>=1200` 的速度跳变，`enterRoom` 末尾同步 `prevPlayerVel_ = pVel_`；`MainActivity.kt:246-248` `onPause` 已 `unregisterListener`，`onDestroy` 亦注销，无后台费电问题。 |

---

## 4. 将要做、还没做什么（待办清单与精确锚点，已按 2026-12-28 重构后代码校准）

用户的大方向（已拍板，继续有效）：
1. 关卡元数据化、灵泉测绘与**双标尺物理动作宏 BFS（§4.3）均已落地**；进地图扩房间前剩下的前置实测项是**挑檐防爬最小尺寸真机/沙盒标定**（§4.4 第 2 条）与 1 个样板改造区实玩；
2. 大地图「**回灵泉才刷新大地图轮廓**」与「宝物只报数量 N/M」已实现，仅剩大地图专用标记图标（灵泉/已杀 Boss/已开捷径）未按三类收束绘制（见 §4.4 第 1 条末尾）；
3. **不动灵诀逻辑、不加新招、不动 22 灵诀点总账**（除非用户明确解除冻结）；关卡变难靠**地图藏物、地形关卡设计、小怪组合与 Boss 关设计**（用户诉求：地图太简单太小、通关太容易）；
4. 灵诀后续如升级只做表现层，且必须「先电脑原型给用户看 → 确认后再装机」。

### 4.1 批次 B（C++ 侧已完成 ✅，离线工具已同步分组/锁/拉杆，仅剩 §4.3 物理模型）
以下均已在当前源码核实，**不要重复实现或改动其数据格式**：
1. **裂墙分组 + 灵蝶去 720px 盲破（已做）**
   - 分组规则（`level.cpp` `loadRoom`）：对初始未被破坏的 `B`/`F` 砖按「**同字符类型 + 上下左右四邻连通**」分配确定性 `breakableGroupIds`（`B` 与 `F` 相邻也分属不同组，斜角相邻不同组）。
   - 技能破墙：`Game::breakTilesInRect` 收集矩形命中的 `gid` 去重后调 `Game::breakTileGroup(gid)` **整组原子破坏**，每格坐标写入 `pd_.brokenTiles`（存档键 `房间:c:r` 格式不变，向后兼容旧档）。前置 `hasLumenSlam` / 灵诀逻辑保持不变。
   - 灵蝶骇入 `D`（`game_player.cpp` 灵蝶更新段 + `level.cpp` `nodeLinks` 构建）：
     - 写了 `@LINK nc nr wc wr` 的 `D` **只破**其显式链接的组（`explicitLinkedNodes` 中的节点不走默认配对）；`@LINK` 若目标不是 `B`/`F`（`gid==0`）会被 C++ 静默丢弃并退回默认配对——现在 `level_tool.py` 会把这种写法直接判为错误。
     - 没写 `@LINK` 的 `D` 默认链接 **`±15` 列 × `±8` 行范围内接触到的所有 `B` 墙组**（整组破，不只破框内那几块），全局 720px 盲破兜底已彻底删除。
     - `D` 被骇入后其自身坐标也写入 `brokenTiles`；重进房 `loadRoom` 会对已骇入 `D` 回溯重开关联 `B` 组。
   - `tools/level_tool.py` **已同步**：`build_room_topology()` 与破组逻辑使用完全相同的分组、`nodeLinks` 规则；且**灵蝶骇入已改为模拟真实 `kButterflySolid` 碰撞飞行**（穿 `%` 和 `-`，但**不能隔着 `#` 或未破 `B`/`F` 隔墙遥控 hack**——旧脚本 540px 直线隔山打牛是错的，已修正并配单元测试）。

2. **门锁 `LOCK` 元数据（已做）**
   - `world.txt` 中 r10、r13 使用 `LOCK <dir> <flag> [cr cg cb] [minCoord maxCoord]`（注意 `1.00 0.25 0.45` 是 RGB 颜色，坐标区间是像素单位、可选，缺省 `0..99999`）。
   - `Game::isExitLocked(int dir, float coord)` 遍历 `room_.meta.locks` 判断 `dir` 与像素坐标区间及 `pd_.hasWorldFlag(flag)`；红光墙绘制在 `game/render/world_renderer.cpp` 同样遍历 `room_.meta.locks` 与 `pd_.hasWorldFlag`；`level_tool.py` 的 `exit_locked_at` 也按 `isExitLocked` 语义同步判断。
   - `pd_.hasWorldFlag(flag)`（`game/data/player_data.cpp`）覆盖 `boss1_defeated`/`boss2_defeated`/`boss3_defeated`/`has_dash`/`has_doublejump`/`has_slam` 及 `flags` 中由 `@LEVER` 等写入的标志。新增 Boss 门锁只需在 `world.txt` 写 `LOCK` 行并配好 `BossSpec.defeatFlag`。

3. **`storyRoomCount()` 与「★ 全清」条件显示（已做）**
   - `WorldLoader::storyRoomCount()`（`level.cpp`）动态统计 `rooms_` 中 `rm.id != "r_cliff"` 的数量；`ui_map.cpp`、`ui_menus.cpp`、`save_manager.cpp` 全部调用 `world.storyRoomCount()`。
   - 「★ 全清」仅在 `mappedCnt >= totalRooms` 时追加显示（`ui_map.cpp`）。**切勿把 18 招灵诀/18 图标的常量顺手改掉。**

### 4.2 批次 C（核心已落地 ✅，只剩表现/冻结层小尾巴）
1. **状态优先级与重力沉降（已做）**：`game/enemies/enemy_system.cpp` `updateEnemies` 循环开头先算 `wasRooted`/`wasStunned` 并各自独立衰减计时器；**`root` 优先级高于 `stun`**——`root` 时速度衰减并对地面怪调用 `moveEnemyBody(..., true, 1350)` 做重力贴地（不再悬空定住，飞行怪保持悬浮设计），`stun` 分支调用 `moveEnemyBody` 做击退位移后 `continue`。灵阱丝茧 `boundAlive = (e.rootTimer > 0.0f)` 仍与 `rootTimer` 绑定，丝茧显示一致。
2. **击退完整 AABB 碰撞（已做）**：敌人统一位移助手 `moveEnemyBody` 构造 `KinematicBody`（`eb.solidMask = kEnemySolid`）调用 `physics_.moveAndCollide(eb, dt, cs)` 做分轴防穿透 AABB 解算并夹紧房间边界，替代了旧的单点探针位移。`applyHitToEnemy` 通过 `hit.applyKnockback`/`hit.knockback` 与 `hit.stunDuration` 驱动（`HitInstance` 结构在 `engine/core/combat_types.h`）。
3. **破盾标签集中化 + 分级抗打断（已做，仅 1 处历史直写保留）**
   - `HitTag`（`LightSlash/HeavyMelee/Skill/AerialMelee/BreakShield/ParryReflect/RawInternalBurst/SelfDedup`）与 `damageEnemy(..., uint32_t hitTags)` 在 `combat_pipeline.cpp` 集中判断：`BreakShield` 统一 `e.shielded = false`，不再有十几处散落置 false。
   - 抗性/韧性：`e.maxPoise > 1 && !e.indestructible` 的小怪引入 `poise`——重型/技能/弹反/破盾类标签命中会重置韧性（防被高伤无限攒破防），轻击扣 `poise`、攒空才给 `0.22s` 硬直。
   - **唯一保留的小尾巴**：`skills_silk.cpp` 千丝穿刺 `pathBox` 路径段仍有 1 处直接写 `e.shielded = false`（其余技能已走标签）。因用户有「灵诀逻辑冻结」红线，**不要为改这行去动灵诀效果**；以后用户明确允许整理灵诀代码时再考虑统一成 `HitTag::BreakShield`。
4. **小怪行为原型参数化（2026-12-28 C 批已做 ✅）**：`EnemySpec`（`content_registry.h`）新增 `behavior`（6 种 `EnemyBehavior` 原型）、`visual`（7 种 `EnemyVisual` 皮肤）与 `customColors` 换色开关及具名 `constexpr` 构建器；`updateEnemies` 按 `spec.behavior`、`renderEnemies` 按 `spec.visual` 驱动，`SporeTurret` 与 `PracticeTurret` 合并为同一 `Turret` 原型（各自 spec 参数保证原行为 1:1）。内置 7 种怪参数已用自测断言锁死防漂移。**以后加常规新怪不改 `enemy_system.cpp`**（只需 `entities.h` 枚举末尾加 1 个名字 + `content_registry.cpp` 加 1 行 `.withXxx(...)`），配方见 `ENGINE_CONTRACT.md` §2。
5. **竞技场红光门真实碰撞（2026-12-28 A 批已做 ✅）**：`PhysicsWorld` 新增 `externalBlockers_`（`setExternalBlockers`，参与 `moveAndCollide` 全方向/探墙/落地/撞顶、`canOccupy` 与 DDA `raycast`）；`Game::syncArenaPhysicsBlockers` 在竞技场激活未清场时注册与绘制完全一致的左右 10px 红光门碰撞盒（进房、每帧玩家 tick 前、竞技场更新后三处同步，清场/离房自动清空）。人和场内怪都走同一物理，谁也穿不出去，飞针射线也射不过光门（自测有专项断言）。
6. **Boss 物理与弹幕现状精确校准（2026-12-28 代码核实 + D 批契约）**：
   - 更正旧文档「三大 Boss 未接物理」的粗略说法：`BossBlighthorn::update`（`boss.cpp:220`）与 `BossVespera::update`（`bosses_extra.cpp:200`）**已调用 `physics.moveAndCollide` 做本体碰撞**；只有悬浮 Boss `BossSolaria` 参数标 `/*physics*/` 走自身浮游轨迹。
   - 所有经 `cb.spawnProjectile` 发出的 Boss 抛射弹均已统一走 `updateProjectiles` 的连续 DDA `raycast` 撞墙；Boss 自管弹幕（冲击波/落晶/突刺/回旋镖/剑雨/光矛墙/激光）是刻意场地机制，`boss.h` 已写明契约禁止画蛇添足加撞墙即散，并提供未来自管直线弹专用的 `stepContinuousBolt` 防穿工具（自测已覆盖高速薄墙防穿断言）。

### 4.3 `tools/level_tool.py` 双标尺物理动作宏 BFS —— ✅ 已完成（2026-12-28 B 批）
- **实现位置**：核心引擎在 `tools/physics_reach.py`（独立模块，带几何版本缓存避免多轮破墙 fixpoint 重算），`level_tool.py` 的 `simulate_world_bfs` 委托调用；离线单元测试在 `tools/test_level_tool_sync.py`（8 套件，纯电脑运行：`python tools/test_level_tool_sync.py`）。
- **两套物理标尺（参数来源已对齐源码，不是手抄跳跃高度）**：
  - **标尺 ① `baseline`（裸装基线）**：直接从 `app/src/main/cpp/math_types.h` 解析 `struct PhysicsConfig` 默认浮点字段（`runSpeed=295, jumpVel=635, gravity=1650, dashSpeed=780`，二段 `doubleJumpVel=715`、冲刺时长 `0.165` 等共享）。
  - **标尺 ② `handheld`（掌机手感）**：按 `save_manager.cpp` 的 `CFG_V2` 映射覆盖为 `runSpeed=400, jumpVel=700, gravity=1650, dashSpeed=900`（对应掌机设置 `CFG_V2 400 700 1650 900`），其余参数与基线共享。**未建模 R2 长按疾跑 1.30× 峰值与疾行玉乘区**（保守取基础跑速，偏稳健）。
- **动作宏与状态规则（按 `game_player.cpp` / `skills_silk.cpp` 源码逐条对齐）**：
  - 以「地面可站立格（落地刷新二段跳与冲刺）+ 贴实心墙格（带 1 位 `dj_avail` 二段剩余标记）」为 BFS 姿态节点，预积分动作宏模板再应用到房间做位掩码碰撞截断：单跳、二段跳、空中冲刺（有 AirDash 才可用）、**初始墙跳与单墙连爬**、灵苞 `O` 下劈 pogo、弹跳菇 `M` 反弹、以及**完整飞针宏**（水平发射、伸针 55 悬停、248px 最大射程、1480 牵引上限 0.24s、灵苞/钩怪出口 `(dir*155,-445)` 刷新双资源、撞墙出口 `(0,8)` 只刷冲刺、空放出口 `(dir*175,-45)` 不刷资源）。
  - **刻意保守不做为必经路径**：下劈尖刺 `^` pogo、借移动小怪当踏板（保证离线找出的路线是免伤稳健路线，不靠极限微操）。
  - **新机关**：灵蝶真实碰撞飞行 hack（不穿 `#`/`B`/`F`）；分组破墙/`nodeLinks`、`LOCK` 像素区间、`@LEVER` 锁存开关与 `@GATE` 开闭位置已进仿真；`@UPDRAFT` 风柱内抬升+刷新冲刺并在柱顶按 `-360` 飞出已建模；`@PLAT` 用平台上方可站立格连通两端近似载人；`@ARENA` 进入内触发区后乐观视为可通关写入 `clearFlag`（**不测战斗难度**）；`@CRUMBLE` 帧时机近似为可站立。
- **门禁用法与策略（重要——别再照旧门禁口径误判）**：
  - `python tools/level_tool.py --strict-gates`：在两套标尺下**都硬查**「零软锁（祭坛 `1` 在 S0、`2` 在 S1、`3` 在 S2 可达）+ Stage 4 全部 18 故事房可达 + 全收集品/祭坛/Boss 可达」，外加几何对称、非法指令 lint 与 `mapChar` 重复检查。
  - **速通偷跑（sequence break）默认是 `SEQUENCE-BREAK NOTE` 提示，不是报错**：物理上用 C++ 公式独立验证过初始墙跳（`vy=600, vx=278`、锁定 `0.082s`、`airAccel=2000`、顶点重力 `0.58`）踢出再拉回墙面只需 `t≈0.417s`，**每次回墙净上升 108.3px（约 3.4 格）**——**开局单墙连爬在真实物理里就是成立的**，飞针空放也是开局自带；关卡按默认参数设计的部分高台/墙体会被这些初始能力越过属于真实速通自由度。若你想专门砌墙封死某段近路，验收时用 `python tools/level_tool.py --strict-gates --strict-order`（会把 `2` 在 S0、`3` 在 S1、`X` 在 S2 这三条顺序偷跑也判为硬错误；`--phys baseline|handheld|dual` 可指定单套或双套标尺）。
- **当前 18 房双标尺实测报告摘要（2026-12-28 实测，未改动任何现有房间砖块）**：
  - **标尺①裸装基线**：S0 达 8 房、只拿祭坛 `['1']`；S1（+AirDash）达 10 房、祭坛 `['1','2']`；S2（+二段跳）达 11 房、祭坛 `['1','2','3']`；S3（+破印+Boss1）达 17 房、Boss `['V','X']`；S4 满能力 **18/18 房、全部祭坛与全收集 0 缺失**。6 条主线能力顺序在裸装下全部守住、零软锁。
  - **标尺②掌机手感（400/700/900）**：零软锁、Stage 4 **18/18 房与全收集 0 缺失**；但会报 `SEQUENCE-BREAK NOTE`：**能力 `3`（LumenSlam，在 `r8`）可在 Stage 1（仅 AirDash、无二段跳）经 `r5` 高台/墙跳组合从 `r5` 顶出口进入 `r8` 提前拿到**。
  - **给用户的决策点（不擅自改关）**：如果你希望掌机玩家也不能提前偷跑进 `r8` 拿能力 3，可以在 `r5` 通往 `top` 出口的高台路径加挑檐/高差或实体门锁（不要用 `LOCK has_slam` 去锁能力 3 自身——应锁其它进度旗标或用几何挑檐封爬墙点，具体改法等你拍板再动）。另注意：关于旧文档「关卡设计者只允许 ≤6 格烟囱跳」的说法已过时，砌墙时按「单墙连跳 3.4 格/次」计算真实爬升能力。

### 4.4 地图与大地图改造（批次 B/C++ 与双标尺工具已就绪，接下来是挑檐实测与样板房）
1. **「回灵泉才刷新大地图轮廓」机制（✅ 已实装；仅剩图钉/图标细化未做）**
   - **已实装的规则与代码位置**（`game/data/player_data.cpp` + `ui_map.cpp`）：
     - 三集合分离：`visitedRooms`（到过）、`mappedRooms`（已绘入大地图）、`pendingMapRooms`（野外走过但尚未回泉测绘）。`recordRoomVisited(roomId, autoMapImmediate)` 中 **`r1` 出生房立即测绘**，其他新房进 `pendingMapRooms`。
     - 大地图迷雾：`ui_map.cpp` 一级大地图按 `pd_.isRoomMapped` 过滤房间轮廓和连线（未测绘不画），未测绘邻居显示门口脉冲小缺口提示；区域切换列表也只列已测绘房间。
     - 灵泉写入：回灵泉调息/灵泉重生调用 `pd_.flushMapAtShrine()` 把 `pendingMapRooms` 并入 `mappedRooms` 并清空待测绘集（`game_player.cpp`、`game_core.cpp`、`ui_menus.cpp` 均有调用点），地图标题显示 `+N 待回灵泉绘入`。
     - **存档持久化真实行名是 `MAPPED_ROOM <roomId>`（单数，在 `game/world/save_manager.cpp`）**，**不是**旧版草稿写的 `MAPPED_ROOMS`（复数）——千万别另造第二个字段。载入有测绘记录的新档时会重建 `pendingMapRooms = visited - mapped`。
     - **旧档迁移策略已落地**：读到没有 `MAPPED_ROOM` 行的旧档时，默认把旧档 `visitedRooms` 一次性视为已测绘（不丢已探索地图），`engine_selftest.cpp` 有对应测试断言。**这项默认策略已由实现定稿，除非你主动要求改策略，否则不用改。**
     - **宝物信息已去坐标化**：世界大地图选中区底部只显示「剩余未拾宝物：N / ★ 本区宝物已全清 / 殿堂或枢纽区域」（`ui_map.cpp` `remItems`），区域详图右上角只显示 `本房秘宝 N/M`，不标未拿宝物坐标。
   - **仍未做的小项（后续地图 UI 单可做）**：
     - **三类专用标记图标未画**：用户拍板的「大地图自动图标只标**灵泉、已击杀 Boss、已开启的捷径**」尚未作为专用图标画在一级大地图上——当前世界地图画的是全清 `*`、当前位置罗盘头图标和未探索门口缺口，没有画灵泉/Boss/捷径专属标记。要做时改 `ui_map.cpp` 一级地图循环即可，保持不剧透原则，手动图钉做不做先问用户。

2. **挑檐防爬最小尺寸实测（动土砌锁区墙之前）**
   - 位移基准表 §4 推导出「封锁竖直墙顶端做向通道内挑出 ≥2 格（64px）、厚 ≥1 格的实心内凹挑檐」可克制无限蹬墙跳，但**尚未在真机碰撞里实测**玩家能否从挑檐外沿斜跳绕过再蹬内侧折返。
   - 建议先用一个测试房（或临时房，不进正式档）在标尺①和标尺②下各测一次挑檐极限折返，定下全图统一的「挑檐宽度 + 倒阶梯帽檐厚度」最小规格（结论直接回填到本节 §4.4 第 3 条）。
3. **砌地图时必须遵守的物理尺寸红线（原 `movement_envelope_baseline_2026-12-27.md` 核心指标已收编于此）**
   - 1 格 = `32px`；角色碰撞箱 `20×28px`（宽 0.625 格、高 0.875 格，能钻 1 格宽竖缝和 1 格高矮洞，贴矮顶无法起跳）。
   - **挡「无二段跳」高台**：垂直净高差必须 **≥ 5 格（160px）**！掌机单跳能跳 4.6 格，**砌 4 格台子挡不住掌机玩家**。
   - **挡「二段跳」高台**：净高差 **≥ 11 格（352px）**（掌机二段满跳 9.4 格）；若附近有弹跳蘑菇 `M` 或灵苞 `O`，蘑菇+二段掌机可达 12.3 格，高台要 **≥ 14 格或加挑檐封盖**。
   - **宽沟不能当能力锁**：开局自带空针就能跨 16.5~20.8 格，满配跨 25~33 格。真要锁能力，用**净高差台阶+挑檐**、**实体裂墙 `B`/封印地板 `F`**、或 **`lockFlag` 实体门/红光墙**。
   - **光溜溜直墙不能锁区**：开局就能无限单墙蹬跳。高墙顶必须加挑檐，或干脆用实体门。
   - **灵苞 `O` 是「三位一体借力点」**：既是下劈 pogo 点（弹 3.1 格 + 刷新二段/空冲）、又是飞针钩点（拉过去 + 1.9 格空翻 + 刷新技能）、又是溯光猛击 Bash 锚点。3~5 格间距成串摆 `O` 等于搭空中无限接力天梯——跑酷房刻意这么设计很好，**封锁线外侧千万别随手摆 `O`**。
4. **地图扩充 / 改关卡文件时的同步纪律**
   - `app/src/main/assets/levels/*.txt` 是由 `tools/build_world_v2.py`（12-26 生成）产出的，目前两者时间戳一致。**改关卡前先定好改哪边**：如果直接手改 `assets/levels/r*.txt` 和 `world.txt`，就**绝不要再跑 `build_world_v2.py`**（会把手改覆盖掉）；最好把修改同步回生成脚本，或者明确弃用生成脚本改为手工维护 txt 并在 README/本文档注明。
   - **改完必跑 `level_tool.py --strict-gates`** 检查：每行无空格（用 `.` 或 `#`）、各行等宽、左右/上下出口 `EXIT` 双向对称且 `minCoord/maxCoord` 区间对齐、`B/F` 封口与门洞连通正确；双标尺零软锁与终局全收集由脚本硬查，若你想确保某能力门连初始墙跳/飞针也偷跑不了，再加 `--strict-order` 验收。
   - **古玉匣 `Y` 与奖励表绑定**：`level.cpp` 的 `roomJadeReward(roomId)`（用函数名搜） 目前按**房间 ID** 映射 12 枚灵玉（`r1,r2,r3,r4,r5,r7,r15,r8,r9,r16,r11,r17` 各 1 个 `Y`）。未映射房间现在返回 `JadeId::Count`（**不发灵玉，只转化为回血回灵**）。如果你在**新房间**放了 `Y`，**必须同时**：① 在 `roomJadeReward` 加上该房间→灵玉映射（且不能和别的 `Y` 房重复发同一枚，除非设计重复转化）；② 同步更新 `game/data/content_registry.cpp` 的 `kJadeDefs` 中那枚灵玉的 `clue` 线索文案（唯一维护表）；③ 注意**同一房间不要放 2 个发不同灵玉的 `Y`**（当前 `roomJadeReward` 一房只对应一枚玉，同房 2 个 `Y` 会发同一枚，第二个变重复转化）。若未来要做「一房多玉匣或自由摆放玉匣」，把灵玉 ID 显式编码进关卡字符或 `(room,c,r)` 映射表并连同 `level_tool.py` 一起改。
   - **收集品坐标 UID 特性**：`J/H/G/Y/K` 的 UID 是 `房间_tag_c_r`。挪动旧收集品位置会让旧位置 UID 消失、新位置 UID 变成未捡（老档会在新位置再刷一个）。`maxHp_` 已有 12 上限钳制不会无限刷血，但**正式改地图前提醒用户备份存档**，测试依然只在槽 3 做。
5. **小怪生态与 Boss 精细化（在批次 C + 地图新标尺之后）**
   - **现状底子**：18 个剧情房目前总共只有 **29 只小怪**（GlowMoth 10、MossCrawler 4、SporeTurret 5、RootSentinel 5、CrystalStalker 5），单房最多 4 只，血量约 `3/3/4/4/8`，每种 1 套简单 AI。6 间房没有普通小怪（`r1` 出生房、`r7` 二段跳祭坛房、`r12` 灵泉枢纽房、`r14` Boss 前最后一间房、`r10/r13` Boss 房）。
   - **玩家痛点**：地图太简单太小、通关太容易。用户明确要求**不改灵诀逻辑、不靠加新招变强，而是靠地图藏物、关卡地形和小怪配合增加挑战**。
   - **推进方向**：先做 1 个「试验改造区」（例如挑 `r5` 菌菇竖井外围或 `r6` 水晶廊做样板，加平台错落、挑檐封锁藏物密室、盾卫+炮台+飞行怪小组合、飞针跑酷奖励线），用双标尺 BFS + 掌机槽 3 实玩验证「新档裸装能打、老手不无聊」，**样板经用户试玩认可后再推广到其他房间**。
   - **Boss 数值/招式**：Boss HP 当前约 95 / 120 / 150（`boss.cpp` / `bosses_extra.cpp`）。若要精调 Boss 血量/阶段/招式密度，先提方案问用户再动；**严禁**让普通灵诀绕过削韧直接眩晕（防永久罚站，见 §1.6），也**严禁**靠砍飞针/瞬移性能来抬难度。

### 4.5 灵诀表现层记录（三套灵印 18 招已全部完成）
- **已完成（全部三套 18 招）**：
  - 织丝灵印 6 招（丝线飞针含用户勾选「附加微光丝星」、丝刃风暴、千丝穿刺、迅影连步、缚丝灵阱、织影瞬华）+ 灵泉实时预览同步；
  - 玄罡灵印 6 招九日道朋克（Taopunk）风表现升级（`aegis_vfx_shapes.h`、`AegisVfxState`）+ 灵泉实时预览同步；
  - 星咏灵印 6 招奥日2 × 空洞骑士表现升级（`astral_vfx_shapes.h`、`astral_vfx_renderer.cpp`、`AstralVfxState`）+ 共享绘图原语抽取（`vfx_shapes.h`）+ 灵泉实时预览同步；
  - 音效与震动：18 招 + 基础动作（普攻/跳/二段/墙跳/冲刺/落地/飞针/玄蝶等）专属震动波形（`HapticPattern` 0..45，原 0..8 不变、新增 37 项）与专属程序化音效（`SfxId` 0..59，原 0..35 顺序不变、末尾追加 24 项）。
- **手感回归门禁**：`tools/engine_selftest.cpp` 已加第 7 套件 `testProtagonistFeelRegression`（锁定 `PhysicsConfig` 全部默认值、主角 20×28 几何与 248px 飞针 / 760px 玄蝶 / 88px Bash 射程、单手爬墙净升 108px 守恒、45° 斜坡、移动平台载人）。
- **未做（待用户点单）**：暂无点单项；用户不点单不主动改。
- **后续若再做新表现的固定流程**：
  1. **电脑端 HTML 原型**：旧 `D:\RP6\prototypes\` 目录已由用户于 2026-12-29 确认全部删除（三套原型均随实装退役）；如需再做新表现原型，新建独立目录/单文件 HTML 给用户双击打开看（内嵌贴图、新旧同屏同步回放、倍速/拖轴对照）。
  2. **硬约束**：原型里新旧两边必须跑**同一个 120Hz 仿真器**，保证位置、弹道、跳伤时刻、伤害数字完全一致，只改 pose 帧编排与视觉层；让用户明确勾选哪几招通过、哪些要微调。
  3. **C++ 只改表现层**：
     - 判定盒、伤害表 `getSkillBaseHitDamage`、耗灵、CD、位移、破墙判定**一行不动**；
     - 新视觉随机用局部确定性哈希（参考织丝的 `silkDetRand`），**不要调用 `rng_`**（避免污染战斗暴击/掉落/粒子随机序列）；
     - 纯视觉计时器在 `updateSpecialEffects` 递减、`enterRoom` 清场（防跨房残留）；特效对象用稳定 `enemyId` 关联并在目标死亡时清理；
     - **画图细节经验**：画细圆环用 `game/render/hero_vfx_renderer.cpp` 匿名命名空间里的 `drawPxRing`（基于 `drawArcLine`），**别用 `drawRing`**（它的 `innerR` 被 clamp ≤0.94，最小环宽也有半径 6%，画不出细线）；`drawYimuVfx` 画织丝/自有配色时 `paletteMode` 传 `0` 保原生色；注意 batch flush 顺序 `sceneVerts_ → worldSpriteVerts_ → yimuHeroVerts_ → yimuVfxAlphaVerts_ → glowVerts_（additive 柔光/亮线）→ yimuVfxAddVerts_`，角色背后残影放 `renderPlayer` 主角之前；不要叠高 alpha 白环/白柔光（会糊成「白太阳」）。
     - 主角动作覆盖走 `renderPlayer` **纯显示帧覆盖**（不改 `heroAnim_` 状态机），受击（`hurtFlash_`）、普攻、冲刺、飞针、下劈、回血时必须立即让位。
  4. **灵泉预览同步**：在 `hero_anim.h` 写共享纯函数（参考已有的 `getThreadStormPoseFrame` / `getPhantomFlurryPoseFrame`），实战 `renderPlayer`（现位于 `game/render/hero_vfx_renderer.cpp`）和 `ui_skill_preview.h` 共同调用，保证两边动作永不漂移。预览框固定 `stage = (526, 104, 368, 148)`（安全内框 `y ≈ [126, 244]`），所有刀光/法阵/折线缩放限制在框内，**别压到「演武观想」标题文字**；循环展示窗口别留大半时间空屏（参考风暴刀环 `u∈[0.04,0.80]`、灵阱 `u>0.34` 的做法）。
  5. **装机验证与清理**：按 §2 离线编译 → `adb install -r` → 槽 3 沙盒试招（左右对称、伤害数字与改前一致、切房无残留、灵泉预览框内正常）→ 删槽 3 与电脑临时文件 → 停在干净主菜单交还用户。

### 4.6 低优先级小尾巴（顺手或用户提及时再改，不阻塞主线）
- ✅ **已修（2026-12-29）**：灵玉线索方位词（`content_registry.cpp` `kJadeDefs`）已按实际坐标改为 「醒光古树（R1）左上高枝秘台」「蚀脉回廊（R16）左上侧高台秘阁」；金刚罡盾灵泉预览动作已随玄罡表现升级对齐 `burst ? Parry : CastSkill`；`skills_silk.cpp` 千丝穿刺护盾剥离已统一走 `Game::applyHitTagsToEnemy`（`HitTag::BreakShield`，不改任何灵诀效果）。
- **Legacy V1 / V4 古董档迁移补点**：`game/world/save_manager.cpp` 的 `!hasV5` 补点与 `SaveManager::migrateLegacyWorldV1Data` 对无 `V5_PROG` 行的远古存档会漏补灵诀点（用户当前存档为 `WORLD_V2`/`V5`/`V6` 新格式，不受影响，无发布兼容需求就不动）。

---

## 5. 推荐推进计划（可直接按阶段派活）

> 给用户的执行建议：每次只让 AI 做一个阶段（或其中明确的一批），完成并验证后再进下一阶段，避免一次改动跨太多系统难以定位回归。下表顺序已按依赖关系排好。

### 阶段 1：批次 B（关卡锁与房间元数据收口）—— ✅ 已完成（2026-12-28），勿重复派工
- **现状**：§4.1 三项（分组裂墙 + 灵蝶去 720px 盲破；`LOCK` 驱动出口/红光墙/离线工具；动态 `storyRoomCount` + 条件「★ 全清」）与 `level_tool.py` 分组/`LOCK` 同步均已落地并通过 `level_tool.py --strict-gates` 与自测套件。
- **可选回归体检（只验不改）**：真机槽 3 沙盒或读档观察打 Boss 前后 `r10`/`r13` 红光墙、灵蝶在本房开配对裂墙、探索率与全清显示正常；测试后删槽 3，绝不碰槽 1/2。

### 阶段 2：批次 C（小怪状态/击退/护盾抗打断收口）—— ✅ 核心已落地（2026-12-28），仅剩灵诀冻结层小尾巴
- **现状**：§4.2 三项核心均已落地（`root`/`stun` 优先级与独立衰减、`moveEnemyBody` 走 `physics_.moveAndCollide` 完整 AABB 击退、`HitTag` 集中破盾 + `poise` 分级抗打断）。
- **剩余唯一代码小尾巴**：`skills_silk.cpp` 千丝穿刺路径 1 处直写 `shielded = false`（受灵诀逻辑冻结保护，未用户许可不动）。
- **建议真机回归（只验不改）**：调试用「引擎调试视图」+ 试炼崖木桩观察击退不卡墙、定身落地且丝茧同步、轻击高韧性怪不无限硬直；Boss 削韧架构（§1.6）未变。

### 阶段 3：双标尺校验落地 + 挑檐实测 —— 地图规则准备就绪（3A/3C 已做 ✅，仅剩 3B 挑檐实测未做）
- **3A. `level_tool.py` 双标尺升级**（§4.3，**已完成 ✅**）：`physics_reach.py` + `--strict-gates` 双标尺零软锁/全收集硬门禁已落地，当前 18 房实测报告摘要与 `r8` 能力 3 偷跑提示见 §4.3（未改现有关卡地形，是否封偷跑近路由用户拍板）。
- **3B. 挑檐极限防爬实测**（§4.4 第 2 条，**未做**）：定下全图挑檐最小规格并回填到本文 §4.4 第 3 条。
- **3C. 回灵泉刷新大地图轮廓**（**已实现 ✅**，仅做真机回归确认）：
  - 验收点：新探非 `r1` 房间不回灵泉时大地图轮廓不提前点亮、地图标题显示「待回灵泉绘入」；回灵泉调息后点亮且重进游戏读档保持；旧档载入地图不丢已探索轮廓；详图仍不剧透暗门颜色与宝物坐标。
  - 可选小尾巴：一级大地图补画「灵泉 / 已击杀 Boss / 已开启捷径」三类专用图标（§4.4 第 1 条末尾）。

### 阶段 4：地图样板改造 → 用户试玩认可 → 分批推广 —— 真正解决「地图小、太简单、通关太容易」
- **第 1 步（单区样板）**：选 1 个区域（建议 2~4 个相邻房间）做立体化与藏物样板：能力锁高台（≥5 格 / ≥11 格净高差 + 挑檐）、飞针跑酷奖励线（刻意用 `O` 灵苞串时明确是设计允许）、分组裂墙/灵蝶解谜、锁门捷径回环、小怪组合（盾+远程+飞行）与藏物暗室（不标坐标，只报 N/M）。
- **第 2 步（样板验收）**：用已落地的双标尺 BFS 验证（`level_tool.py --strict-gates` 双标尺零软锁与全收集绿；对刻意封锁的能力密室/捷径加跑 `--strict-order` 验证不被单墙连跳/飞针偷跑）+ **用户在掌机上亲自用槽 3 试玩样板**，确认难度与手感。离线 BFS 绿灯不能替代真机试跳。
- **第 3 步（分批推广）**：按区域分批推广到全图（需要扩房间数量时同步维护 `world.txt`、房间 txt 与生成脚本策略、检查 `roomJadeReward` 与灵玉线索、`storyRoomCount` 自动适配新房数）。
- **全程红线**：不改灵诀逻辑/点数；不改飞针/瞬移/疾跑手感；测试只用槽 3；每完成一个大区块单独汇报给用户。

### 并行可选线（随时插单，但不与地图大改混在同一批提交）
- **玄罡 / 星咏灵诀表现升级**：只在用户明确说「做玄罡/星咏的技能动画原型」时启动，严格按 §4.5 五步流程走。

---

## 6. 重要资料与参考文件索引

| 内容 | 路径 | 备注 |
|---|---|---|
| 本交接文档 | `D:\RP6\glimmerdeep\AI_HANDOFF.md` | 最新状态以本文 + 当前代码为准 |
| 项目概览 README | `D:\RP6\glimmerdeep\README.md` | 面向项目结构与常规构建 |
| 历史审查与位移基准（已收编） | 原 `D:\RP6\review_report_*.md` / `movement_envelope_baseline_*.md` | 两份外部 `.md` 原文件已不在磁盘上；全部真伪核对与核心位移尺寸红线已直接收编在本文 **§3.2** 与 **§4.4** |
| 引擎封板与拓展契约 | `D:\RP6\glimmerdeep\ENGINE_CONTRACT.md` | 引擎模块边界、新技能/新怪（原型链式配置）/新 Boss/新机关标准插槽与自动门禁说明（含 A~D 加固后口径） |
| Git 基线与版本保护 | `D:\RP6\glimmerdeep`（`.git`，远端 `origin` = `https://github.com/qll-aria/glimmerdeep`，**公开仓库**）+ 标签 `v1.0-foundation-seal` | 原 `D:\RP6\glimmerdeep.zip` 与 `D:\RP6\backups\` 已由用户删除；回退参照用 `git show`/`git diff` 对照标签，**禁止擅自 reset/clean** |
| 灵诀表现原型（已删除） | 原 `D:\RP6\prototypes\`（织丝/玄罡/星咏三套 HTML + `*_proto_src`） | 三套灵印实装完成后，用户于 2026-12-29 确认**全部删除**；视觉标杆以当前 Git 中的实战渲染与 `ui_skill_preview.h` 为准 |
| 亦木美术素材 | `D:\RP6\亦木皮肤-RP6` | 用户提供的皮肤素材目录 |
| 丝之歌原作目录（Mono 版） | `D:\Silkso\Hollow Knight Silksong` | 只读调研参考：`Assembly-CSharp.dll`（`MapZone`、`PlayerData`、`TransitionPoint`、`PersistentBoolItem`、`BattleScene` 等）、`catalog.bin`（590 场景） |
| 丝之歌手感参考视频（掌机内） | `/sdcard/Movies/screen-20261227-122427.mp4`（飞针）<br>`/sdcard/Movies/screen-20261227-122555.mp4`（瞬移 Dash） | 若用户疑问手感，可用 `.venv` 的 cv2 抽帧对照原作 |
| 一键真机自测脚本 | `D:\RP6\glimmerdeep\tools\run_engine_selftest.py` | 自动交叉编译（`-UNDEBUG`+`-Werror`）、推 `/data/local/tmp` 跑 6 套件、校验真实存档哈希不变并自动清理 |
| 工作区持久记忆（工程外目录） | `D:\RP6\.workbuddy\memory\MEMORY.md`<br>`D:\RP6\.workbuddy\memory\2026-12-27.md`<br>`D:\RP6\.workbuddy\memory\2026-12-28.md`<br>`D:\RP6\.workbuddy\memory\2026-12-29.md` | 红线速记与每日变更日志（在工程目录外，不进 Git 仓库） |

---

### 给下一位 AI 的最后一句叮嘱
**这个项目现在有 Git 基线（`v1.0-foundation-seal`），用户的正式存档和掌机手感都是真金白银试出来的。** 做任何改动前问自己四句话：
1. 我动的这块是不是 §1 里用户拍板保留的手感/棋盘/灵诀逻辑？是 → **停手，先问用户**。
2. 我有没有开独立分支（不在 `main` 上和别的 AI 抢共享文件）、只在槽 3 测试、绝不卸载、绝不碰槽 1/2？没有 → **先补上再动手**。
3. 我改的映射/配置/注册表/生成脚本，上下游（C++ 逻辑、`game.h`/`entities.h`、`content_registry.cpp`、渲染、`level_tool.py`、灵泉预览 `ui_skill_preview.h`、存档迁移）是不是都同步了？漏了一个 → **先对齐再装机**。
4. 改完后我有没有跑 **`-Werror` 离线编译 + `level_tool.py --strict-gates` + `python tools/run_engine_selftest.py`**，并把本文里对应任务的「已完成/未做」状态同步改掉，避免下一个 AI 重做一遍？
