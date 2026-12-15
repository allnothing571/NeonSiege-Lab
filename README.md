# 霓虹防线 · Neon Siege

一个可完整游玩的俯视角霓虹竞技场肉鸽射击游戏，同时是一个**自建的外挂与反外挂研究靶场**：在可控、可复现、可观测的射击游戏上研究外挂行为与反外挂检测。
A top-down neon arena roguelite shooter, built as a self-contained **cheat & anti-cheat test range**.

---

## 一、外挂与反外挂靶场

### 为什么是靶场

反外挂研究常见的两难是：拿别人的线上游戏做实验既不可控也不合法，从零做一整个高保真射击游戏成本又太高。霓虹防线把两者折中：它本身是一个能完整玩通的独立游戏，同时把"可复现、可观测、可对照"做成核心设计，供防御性研究与教学使用。

- **自建、授权、可控**：游戏规则、数据结构、存档与回放全部在本仓库中，可对自己或已获授权的目标做最小化实验，不涉及第三方游戏或线上服务。
- **确定性可复现**：战斗核心为 60 Hz 固定步长确定性仿真，由随机种子驱动；地图、规则集、内容版本、回放格式版本随回放一并记录，同一回放可还原同一局。
- **可观测**：核心只输出只读快照（`GameSnapshot`）、事件流（`GameEvent`）与回放帧（`ReplayFrame`），覆盖开火、命中、伤害、换弹、选卡、死亡、得分等关键行为，检测算法直接消费这些数据。
- **反外挂侧已先落地**：9 个独立检测算法与统一证据结构 `DetectionEvent` 已实现并有单元测试；外挂样本/注入实验仅在自建程序范围内进行。

### 靶场数据流

```text
          ┌──────────────────────────────────────────────────────────┐
          │ Simulation：纯 C++ 确定性战斗核心（60 Hz 固定步长）          │
          │ runSeed / 地图 / GameplayRuleset / 内容版本 / 回放格式版本   │
          └───────────────┬──────────────────────────────────────────┘
                          │ 只读 GameSnapshot + GameEvent 流 + ReplayFrame
          ┌───────────────▼──────────────────────────────────────────┐
          │ DetectionEvent + 9 个检测器（离线算法，neon_core）          │
          │ 自瞄 / 自动开火 / 自动闪避 / 加速 / 瞬移 / 生命 / 伤害 /      │
          │ 得分 / 透视（无视野锁定）                                   │
          └───────────────┬──────────────────────────────────────────┘
                          │ DetectionEvent：tick、类型、对象、置信度、证据
                告警 · 离线分析 · 后续运行时接入
```

### 反外挂检测模块（当前已实现，离线）

| 检测目标 | 检测器 | 默认判定规则 | 状态 |
| --- | --- | --- | --- |
| 自瞄辅助 | `AimAssistDetector` | 瞄准角偏差 ≤ 0.5°，连续 5 个样本 | 单元测试覆盖 |
| 自动开火 | `AutoFireDetector` | 基于回放帧/事件连续 2 个样本 | 单元测试覆盖 |
| 自动闪避 | `AutoDodgeDetector` | 反应 ≤ 0.15 s、威胁持续 ≤ 0.35 s、侧向分量 ≥ 0.8，连续 3 个样本 | 单元测试覆盖 |
| 加速异常 | `SpeedDetector` | 相对容差 10%，连续 3 个样本 | 单元测试覆盖 |
| 瞬移异常 | `TeleportDetector` | 单步位移超出允许距离 | 单元测试覆盖 |
| 生命异常 | `HealthDetector` | 超过上限或无事件的生命变化 | 单元测试覆盖 |
| 伤害异常 | `DamageDetector` | 单帧伤害超出允许值 | 单元测试覆盖 |
| 得分异常 | `ScoreDetector` | 分数变化与敌人死亡事件不一致 | 单元测试覆盖 |
| 透视 / 无视野锁定 | `EspDetector` | 无视线仍持续对准目标（≤ 1°，3 样本） | 单元测试覆盖 |

所有检测器输出统一的 `DetectionEvent`（`tick`、`type`、`subjectId`、`confidence` 与 `DetectionEvidence{observedValue, expectedValue, deviation, sampleCount, position}`），可作为告警、离线分析或后续运行时接入的输入。

> **现状边界**：这些检测器目前只作为离线算法库存在——编译进 `neon_core`，由 `exercises/day6_*` 单元测试覆盖；**尚未接入实时游戏循环**，发布包也不提供反作弊保护。仓库内不包含任何通用外挂、注入器、绕过工具或外挂样本。

### 可做与不可做的实验

- 可做（既有能力）：基于固定种子构造对局、导出/分析事件流与回放帧、对检测算法做对抗回归（如调整自瞄角容差、加速容差、样本数）。
- 可做（自建范围内，规划/研究性质）：对本项目自身做内存修改、存档篡改、输入伪造/重放实验，并在取得实测后为靶场增加完整性校验、反调试与行为检测——这些属于后续工作，不是当前已发布功能。
- 不可做：不针对第三方游戏、线上服务或他人设备开展外挂/攻击实验；不发布可直接用于非授权目标的外挂或绕过工具。

---

## 二、游戏内容（当前版本）

### 版本与内容开关

- **第 1 版（Original，content version 1）**：直接双击 `NeonSiege.exe` 启动，有意保留为默认启动内容。
- **第 2 版（Extended，content version 2）**：当前主要开发内容，用 `--roguelite-content-version=2` 启动（发布包中提供 `Start-v2.cmd`）。
- 内容版本决定波次规模（第 2 版每波最多 16 个敌人）与卡池节点；战斗规则集使用 `GameplayRuleset::Roguelite`。旧 `Legacy` 规则集、旧升级系统与旧回放格式仍保留在核心库中并有测试覆盖。

### 第 2 版核心循环

- **十波竞技场**：撑过全部波次后进入胜利；每波波间通过`选卡`强化自己，第 5、9 波不提供选卡。
- **三张随机地图**：`Crossfire`（交叉火力）、`Split Corridors`（分裂走廊）、`Broken District`（破碎街区）；开局随机挑选一张并避免与上一局重复，障碍布局与碰撞由核心地图数据定义。
- **敌人**：追踪兵（Chaser）、射手（Shooter）；第 6、8、10 波加入枪骑精英（Lancer）；最终波为 Boss 堡垒（Bastion）——冲撞、扩散冲击环，生命低于 40% 进入一次性狂暴。
- **有界增援**：Boss 与精英的召唤都有明确数量上限与前摇预警，不会无限刷怪。
- **选卡**：第 1 波后三选一核心；第 2、3、4、6、7、8 波各获得一张强化卡（随机三选一）。
- **表现与音频**：13 张运行时贴图（玩家、追踪兵、射手、枪骑、Boss、2 种弹体、3 张地图的背景与障碍各 2 张）与 14 个程序合成音效；无音乐。贴图缺失时回退为彩色矩形，不阻塞启动。

### 升级卡池

核心（三选一，第 1 波后）：

| 核心 | 效果 |
| --- | --- |
| 聚焦射击 Focus Fire | 连续命中同一目标逐步提升伤害，中断 1.5 秒后重置 |
| 贯穿弹道 Piercing Rounds | 首个目标承受 1.10× 伤害；弹体继续贯穿 1 个额外目标，额外目标承受 0.60× 伤害 |
| 电弧联动 Arc Link | 每 3 次普通弹体命中触发电弧：主目标追加 0.40×，并向 150 像素内最多 2 个目标连锁，各 0.40× |

专属强化（围绕对应核心，各 1 级）：

| 卡 | 效果 |
| --- | --- |
| 深度聚焦 Deep Focus | 聚焦射击每次积累 15% 伤害，上限提升到 45% |
| 锁定动能 Lock Momentum | 击杀后把聚焦加成保留给下一个目标 1.5 秒 |
| 深度贯穿 Deep Penetration | 贯穿额外目标上限提升到 2 个 |
| 贯穿增幅 Penetration Amplifier | 额外目标倍率提升到 0.85× |
| 延伸回路 Extended Circuit | 电弧连锁目标上限提升到 3 个 |
| 集中放电 Concentrated Discharge | 电弧主目标追加倍率提升到 0.80× |

通用强化（不依赖核心，各 2 级）：

| 卡 | 每级效果 |
| --- | --- |
| 伤害强化 Damage Boost | 基础伤害倍率 +15%（最终倍率 = 1 + 0.15 × 等级，非叠乘） |
| 射速提升 Fire Rate | 开火间隔 = 基础间隔 / (1 + 0.10 × 等级) |
| 弹药系统 Ammo System | 弹匣容量 +3 发，换弹时间 -0.10 秒（下限 0） |
| 装甲核心 Armor Core | 最大生命 +15，选择时立即恢复 15 点生命 |
| 机动校准 Mobility Calibration | 移动速度 +8% |
| 弹道校准 Ballistic Calibration | 散布 -1°，弹速 +60 像素/秒 |

### 操作

- `W A S D` 移动，鼠标瞄准，按住鼠标左键射击。
- `R` 换弹；在结束画面按 `R` 重开。
- `Esc` 暂停/继续；暂停或结束画面按 `Enter` 返回主菜单。
- 菜单与选卡：方向键或 `W A S D` 选择，`Enter` 确认，或鼠标悬停/点击。

### 界面、设置与存档

- 界面为中文/English 双语，可在设置中切换；设置项还包括 4 档窗口尺寸（960×540 / 1280×720 / 1600×900 / 1920×1080）、窗口/无边框全屏、主音量与音效音量。
- 设置与最高分保存在 `%APPDATA%\WangJiyi\NeonSiege`（`settings.txt`、`high_score.txt`），均为**明文文本**——便于靶场做存档篡改实验，也意味着本地最高分可被手工改写（已知设计，不是安全存储）。
- 不附带字体，运行时依次尝试微软雅黑/黑体/宋体/Arial；默认中文，可在设置切换到英文。

---

## 三、构建与运行

环境：Windows 10/11 x64、Visual Studio 2022（MSVC x64）、CMake ≥ 3.21。首次配置会通过 `FetchContent` 从 GitHub 拉取 SDL2 2.32.4、SDL2_image 2.8.12、SDL2_mixer 2.8.2、SDL2_ttf 2.24.0（均为静态链接，需要网络）。

```powershell
cmake -S . -B out/build/x64-Publish -G "Visual Studio 17 2022" -A x64
cmake --build out/build/x64-Publish --config Debug
cmake --build out/build/x64-Publish --config Release
```

构建结束后 `assets/` 会复制到可执行文件目录，可直接运行：

```powershell
.\out\build\x64-Publish\Release\NeonSiege.exe                                  # 第 1 版内容（默认）
.\out\build\x64-Publish\Release\NeonSiege.exe --roguelite-content-version=2    # 第 2 版内容
.\out\build\x64-Publish\Release\NeonSiege.exe --smoke-test                      # 自动冒烟后退出
```

打包发布（需先完成 Release 构建）：

```powershell
powershell -File tools/package_release.ps1 -BuildLabel <发布标签> [-ProbeAudio]
```

脚本会把冻结的 `NeonSiege.exe`、`assets/`、`release/` 模板（`Start-v2.cmd`、`README.txt`、`THIRD_PARTY_NOTICES.txt`、`.itch.toml`）打包到 `out/release-staging/`，校验 27 个运行时素材与可执行文件，再生成 `out/releases/NeonSiege-*.zip`；不删除旧包、不覆盖已有文件、不构建、不上传。

---

## 四、测试与验收

- 共 **63 个 CTest 目标**（Debug/Release 各构建一次）：核心类型/碰撞/武器/弹体/敌人/波次、`ReplayTape`、`DetectionEvent` 与 9 个检测器、地图目录、素材与音频目录/管理器/设置、旧升级系统、波次难度、9 个肉鸽目标（Catalog / Progression / Combat / Integration / Encounters / Reinforcements / Elites / Bosses / Visuals）、前端与呈现事件、`NeonSiegeSmoke` 冒烟。
- 测试宏（`CHECK_EQ` / `CHECK_TRUE` / `CHECK_FALSE` / `CHECK_NEAR`）失败后不中断；每个用例返回累计失败数，CTest 以非 0 判定失败。

```powershell
ctest --test-dir out/build/x64-Publish -C Debug --output-on-failure
ctest --test-dir out/build/x64-Publish -C Release --output-on-failure
ctest --test-dir out/build/x64-Publish -C Debug -R "Roguelite" --output-on-failure    # 9 个肉鸽定向目标
```

- 最近记录在案的验收：Boss 狂暴节奏修正版由用户在 Debug 与 Release 下完成**定向 9/9、完整 63/63**（构建退出码 0），记录见 [docs/roguelite_phase2_acceptance.md](docs/roguelite_phase2_acceptance.md) 第 24.11 节。Windows 完整回归时曾把 `TEMP`/`TMP` 指向项目内临时目录（`out/build/x64-Publish/Testing/RogueliteTemp`），结束后恢复。
- 该验收限定在回归与手动试玩范围内，**不代表**平衡完成、10–15 分钟单局目标达成或分发测试通过；默认启动仍为第 1 版内容。

---

## 五、工程结构

```text
src/core/      纯 C++ 确定性战斗核心：Simulation、武器/敌人/弹体/地图/障碍/波次、
               旧升级系统、Roguelite 核心与强化目录/选择/战斗/近战/射手/增援/精英/Boss、
               ReplayTape、DetectionEvent 与 9 个检测器
src/sdl/       SDL2 表现层：渲染、输入、音频、素材与设置、霓虹视觉与特效
src/windows/   应用图标资源
src/           GameApplication（应用状态机）、SaveData、main
exercises/     自动化测试与验收：day1–day7 基础与检测器、commercial_* 商业内容、
               roguelite_* 肉鸽内容与集成验收
assets/        运行时贴图与音频（来源与条款记录见 assets/ASSET_SOURCES.md）
resources/     应用图标源文件与导出结果
release/       发布包模板（Start-v2.cmd、README.txt、.itch.toml、第三方声明）
tools/         发布打包、应用图标导出、音效合成/校验、素材验收脚本
docs/          阶段验收、音频升级手册、itch 商店页草稿
```

---

## 六、当前状态与已知限制

- **发布准备**：已创建首个 Windows x64 测试包并完成解压/启动验证；带应用图标的新构建尚需重新打包；itch.io 桌面客户端验证、第三方与素材权利复核、公开发布批准仍在待办（见 [docs/itch-store-page-draft.md](docs/itch-store-page-draft.md) 与验收文档第 25 节）。截图与封面尚未拍摄。
- **反外挂能力**：检测模块目前为离线算法 + 单元测试，未接入运行时，也不在发布包中生效；没有内存/存档完整性校验、反调试、行为检测上报或排行榜反作弊。
- **回放**：`ReplayTape`（格式 v5，兼容读取 v1–v4）与 `ReplayFrame` 的录制/读写/还原已实现并有测试；游戏客户端尚未自动录制或导出回放。
- **平台与分发**：仅 Windows x64；单人，无联网、无成就；运行时会打开控制台窗口；可执行文件未签名（可能触发 SmartScreen，需要 MSVC x64 运行库）。
- **表现**：无音乐；部分美术使用生成式 AI（OpenAI 图像生成，含枪骑/Boss 贴图与 2026-10-20 选定应用图标），代码在 AI 辅助下编写/修改；14 个音效全部由 `tools/generate_audio_assets.py` 算法合成（非 AI 音频）。素材来源记录见 `assets/ASSET_SOURCES.md`、`release/THIRD_PARTY_NOTICES.txt`。
- **光敏提示**：包含快速闪烁的红色效果（Boss 狂暴）、明亮冲击波与大量发光弹幕。
- **未完成**：六张专属卡的进一步深度覆盖、详细人工验收、流派平衡、10–15 分钟波次曲线目标。

---

## 七、研究与使用边界

- 本项目仅用于**自建程序与已授权环境**中的游戏安全研究与学习；不对第三方游戏、线上服务或他人设备开展外挂/攻击实验。
- 仓库不提供通用外挂、注入器、绕过工具或盗版资源；检测模块仅用于防御性研究与测试。
- 游戏发布包不提供任何反作弊保护；请把发布包视为普通单机游戏，把本仓库视为研究/靶场工程。

---

## 八、文档与素材

- 玩家说明（发布包内）：[release/README.txt](release/README.txt)
- 肉鸽第一阶段验收：[docs/roguelite_phase1_acceptance.md](docs/roguelite_phase1_acceptance.md)
- 肉鸽第二阶段验收（当前主记录，含发布准备与已知问题）：[docs/roguelite_phase2_acceptance.md](docs/roguelite_phase2_acceptance.md)
- 音频升级手册：[docs/commercial_audio_upgrade_manual.md](docs/commercial_audio_upgrade_manual.md)
- itch.io 商店页草稿：[docs/itch-store-page-draft.md](docs/itch-store-page-draft.md)
- 素材来源与清单：[assets/ASSET_SOURCES.md](assets/ASSET_SOURCES.md)、[assets/README.md](assets/README.md)
