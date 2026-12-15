# 肉鸽第二阶段：构筑与真实战斗、选择界面的完整接入

本文件记录第二阶段的实现范围、历史运行证据与当前待验收项。
用户已手动完成此前版本的两配置构建与完整回归，以及卡片换行和贯穿弹
外观的人工验收；具体记录见第 12 节。第 10 节早期编译失败记录是历史，
不能当作当前结果。

**Current status (public test release preparation): Release-preparation files saved; packaging, itch client validation, rights confirmations and publication remain pending.** See section 25. Gameplay acceptance in 24.11 still stands; default startup remains Original v1.

*Previous latest status (Bastion Boss gameplay acceptance, still valid):* "The corrected rage-pacing revision passed owner-run acceptance (Debug: build exit 0, targeted 9/9, full 63/63; Release: build exit 0, targeted 9/9, full 63/63), and the owner completed the manual trial with no further suggestions." See section 24.11. Comprehensive balance, the 10–15-minute run target and distribution testing are not accepted; default startup remains Original v1.

*Historical Boss status (superseded):* "Rage-pacing revision saved; awaiting owner rebuild and retest."

*Historical Boss status (superseded):* "Cover-test correction saved; awaiting owner rebuild and retest."

*Historical Boss status (superseded):* "Tuning corrections saved; awaiting owner rebuild and retest."

*Historical Boss status (superseded):* "Debug build passed; Debug targeted 7/9 (one RogueliteElites and two RogueliteBosses assertions failed). Corrections saved; awaiting owner rebuild and retest."

*Historical Boss status (superseded):* "Implementation saved; static review only. Not reconfigured, built, tested or played." See section 24. Default startup remains Original v1. The accepted 62-target baseline below predates this Boss revision; it does not verify these changes.

**Accepted Lancer baseline:** The Lancer elite passed owner-run Debug and Release acceptance (Debug: build exit 0, targeted exit 0, full 62/62; Release: build exit 0, targeted 8/8, full 62/62), and the version-2 manual trial gave positive feedback. See section 23.15. Extended v2 remains under staged development. Boss encounters, comprehensive balance and the 10–15-minute run target are not accepted.

*Historical Lancer status (superseded):* "Debug build passed; targeted 7/8 (one cover-preparation assertion remaining). Cover preparation correction saved, awaiting rebuild and retest."

**Status (Extended-v2 combat visual refresh, accepted): The visual refresh passed owner-run Debug and Release targeted (7/7) and full regression (61/61) acceptance, and the version-2 manual trial reported no issues.** See section 22.11. At the time of that acceptance the Lancer elite was only a design proposal; its implementation status is in section 23.

*Historical visual-batch status (superseded):* "Owner-run reconfiguration and Debug build passed; Debug targeted tests passed 6/7 (4.81 s, exit 8). One upward-tail test expectation has been corrected; awaiting rebuild and retest."

**Current status (stage 3, accepted): Stage 3 passed owner-run Debug and Release targeted and full regression acceptance. The version-2 stage-3 manual trial was completed with positive owner feedback.** Details in the stage-3 summary immediately below and in section 21.12.

### Stage-3 acceptance summary (new roguelite content, stage 3: bounded reinforcements; owner-run results, not executed or environment-verified by Claude or Codex)

- **CMake reconfiguration (owner-run):** exit code 0.
- **Debug (owner-run):** build exit code 0; Roguelite targeted tests (`RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`) **6/6 passed**, total **3.53 s**, exit code 0; full CTest **60/60 passed**, **17.41 s**, exit code 0.
- **Release (owner-run):** build exit code 0; the same 6 targeted tests **6/6 passed**, total **1.42 s**, exit code 0; full CTest **60/60 passed**, **12.13 s**, exit code 0.
- **Not claimed:** the builds are not claimed to be warning-free.
- **Regression procedure:** the full regressions used the supplied owner-run procedure, which temporarily set `TEMP`/`TMP` to `out/build/x64-Publish/Testing/RogueliteTemp` and restored the original variables in `finally`. This is owner-reported execution, not an environment verified by the agents.
- **Manual feedback:** the owner launched the Release game with `--roguelite-content-version=2` and reported "都挺不错的" (overall positive). This is recorded as positive feedback from the stage-3 manual trial; it is not a claim that every visual, placement, collision, degraded-completion or timing edge case was individually verified.
- **Accepted scope (only):** Extended-only bounded Chaser reinforcements using table B; production-profile integration; the warning and placement lifecycle; completion gating; bounded forfeiture and persistent degraded reporting; and the determinism and replay behaviour covered by the current tests.
- **Content versions:** default startup remains Original content version 1. Extended content version 2 remains under staged development.
- **Counts:** `RogueliteReinforcements` 24 internal cases; `RogueliteEncounters` 43; `RogueliteIntegration` 44; full CTest 60 targets. Historical 58- and 59-target records stay as historical.
- **History retained:** the first stage-3 Debug targeted run was 5/6 (4.54 s, exit code 8; the empty-arena assertion failed as a scenario-preparation problem; see 21.11). The hard-deadline and replay corrections (21.10) and the empty-arena scenario correction (21.11) are kept as recorded.
- **Not completed:** elites, Boss encounters, comprehensive balance and the 10–15-minute per-run target. The production enemy-projectile `DamageApplied` event still lacks `targetId`, the coincident-centre zero-direction shot skip is still untested, and the pre-existing silent skip of initial enemies that fail placement remains.

*Historical stage-3 status (superseded by the line above):* "Owner-run Debug build passed and Debug targeted tests were 5/6 (one `RogueliteReinforcements` scenario-preparation failure); the test-only correction for it is saved but not yet rebuilt or retested. Full regression and Release have not been run for stage 3."

**Current status (stage 2, accepted): Stage 2 passed owner-run Debug and Release targeted and full regression acceptance. The version-2 shooter manual trial was completed with no issues reported.** Details in the stage-2 summary immediately below and in section 20.7. The stage-1 block that follows it is kept as historical evidence for stage 1 only.

### Stage-2 acceptance summary (new roguelite content, stage 2: ordinary shooter; owner-run results, not executed or environment-verified by Claude or Codex)

- **Debug (owner-run):** build exit code 0; Roguelite targeted tests (`RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`) **5/5 passed**, total **3.31 s**, exit code 0; full CTest **59/59 passed**, **14.58 s**, exit code 0.
- **Release (owner-run):** build exit code 0; the same 5 targeted tests **5/5 passed**, total **1.15 s**, exit code 0; full CTest **59/59 passed**, **11.88 s**, exit code 0.
- **Not claimed:** no new CMake reconfiguration result was supplied for this round, and the latest builds are not claimed to be warning-free.
- **Regression procedure:** the full regressions used the supplied owner-run procedure, which temporarily set `TEMP`/`TMP` to `out/build/x64-Publish/Testing/RogueliteTemp` and restored the original variables in `finally`. This is the supplied procedure, not an environment independently verified by the agents.
- **Manual feedback:** the owner ran the normal Release entry `NeonSiege.exe --roguelite-content-version=2`. Version-2 shooter manual trial completed; the owner reported no issues. This feedback is not extrapolated to exhaustive verification of every geometry, timing boundary, visual condition, balance scenario, or the full game.
- **Accepted scope (only):** Extended-only removal of ordinary shooter body-contact damage and contact self-destruction; preservation of genuine enemy-projectile damage; the 0.60-second Extended warning and the warning-ring presentation; warning cancellation and restart, cooldown, pause, cleanup, content-version isolation, and the scenarios covered by the current tests.
- **Content versions:** default startup remains Original content version 1. Extended content version 2 remains under staged development.
- **Counts:** `RogueliteEncounters` 43 internal cases (27 stage-1 + 16 stage-2); `RogueliteIntegration` 44 internal cases; full CTest 59 targets. Historical 58-target records stay as historical.
- **Outstanding:** coincident-centre zero-direction skipping is not covered; the existing production enemy-projectile `DamageApplied` event lacks `targetId` and was not fixed in this batch; reinforcements, elites, Boss encounters, comprehensive balance, and the 10–15-minute per-run objective remain unfinished.

### 本轮实测数据与验收结论（新版肉鸽第一批，用户手动执行并提供，代理未独立运行或核实环境）
- **CMake 重新配置退出码**：0。
- **Debug 配置实测数据（用户手动执行并提供）**：
  - 重新构建退出码：0；
  - 编译器警告说明：最新构建仍存在 C4127（常量条件表达式）警告，但构建成功（退出码 0）；明确不宣称已零警告，本轮不修改代码；
  - 五项肉鸽定向测试（`RogueliteCatalog`、`RogueliteProgression`、`RogueliteCombat`、`RogueliteIntegration`、`RogueliteEncounters`）：**5/5 全部通过**，总耗时 **2.30 秒**，退出码 0；
  - 完整 CTest 回归测试：**59/59 全部通过**，总耗时 **14.26 秒**，退出码 0。
- **Release 配置实测数据（用户手动执行并提供）**：
  - 重新构建退出码：0；
  - 五项肉鸽定向测试（5 项同上）：**5/5 全部通过**，总耗时 **1.07 秒**，退出码 0；
  - 完整 CTest 回归测试：**59/59 全部通过**，总耗时 **10.87 秒**，退出码 0。
- **回归执行环境说明**：完整回归按提供给用户的方案，在项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量，并通过 `finally` 恢复；此为提供给用户的执行方案，不声称代理独立核实了环境。
- **用户手动试用反馈与范围限定**：
  - 用户使用 Release 正常游戏入口启动：`NeonSiege.exe --roguelite-content-version=2`，试用后反馈“正常”；
  - 本轮仅记录为“新版启动及初步试用反馈正常”；
  - 严格注明不能宣称全部视觉、攻击躲避、碰撞边界及手感清单（第 8.4 节清单）已人工逐项验收；
  - 自动化通过结论严格限定于当前测试覆盖范围；
  - 默认启动仍为 Original 内容版本 1；Extended 内容版本 2 仍处于逐批开发中；
  - 本批仅包含内容版本基础、普通 Chaser 主动近战、只读快照与预警、回放格式 5 及显式试用入口；
  - 不得声明射手调整、增援、精英、Boss、10–15 分钟单局目标或整个新版关卡已完成。
- **数量口径明确区分**：
  - `RogueliteIntegration` 内部注册 **44 项**用例；
  - `RogueliteEncounters` 内部注册 **27 项**用例；
  - 当前完整 CTest 目标预期与实测均为 **59 项**；
  - 历史批次 58 项 CTest 目标记录保留原样，未作改写。
- **历史记录与演进历程保留（真实历史不改写）**：
  - 首次 Debug 构建退出码 1 及 C3615 修复（`RogueliteContentVersion.h`）；
  - 此前定向测试 4/5 通过、耗时 6.57 秒、退出码 8（`RogueliteEncounters` 原第 1436 行与原第 2505 行两条准备断言失败）；
  - 两处测试准备返工修正记录已落盘并经验证：真实地图掩体短距离躲避与停步保持、`checkInvulnerableRejectionDoesNotRetry` 事件契约对齐与断言安全退出；
  - 历史失败记录真实保留，历史各批次（2A、2B 第一/二/三小批、电弧障碍补充批次）证据独立保留。
- **第二批与后续保留待办**：
  - 第二批拟处理新版射手的碰撞伤害与碰撞自毁，以及射击预警（本轮仅记录为后续计划，不修改任何实现）；
  - 继续保留增援、精英、Boss、三核心与 12 张卡综合平衡评估、10–15 分钟单局波次曲线与节奏调优待办。
- **操作确认**：代理仅修改本验收文档，未运行构建、测试、游戏或 Git 命令，未联网，不写 memory。

---

状态更新（2B 第三小批及补充批次均已通过本轮 Debug 与 Release 自动化验收，用户手动执行并提供）：
- **2B 第三小批（电弧专属卡及双顺序组合真实战斗测试）**：已通过自动化验收，实测数据如下（均由用户手动执行并提供，代理未独立运行或核实）：
  - **Debug 配置**：完整重新构建退出码 0；四项肉鸽定向测试（RogueliteCatalog、RogueliteProgression、RogueliteCombat、RogueliteIntegration）4/4 通过，耗时 5.53 秒，退出码 0；完整回归 58/58 通过，耗时 29.66 秒，退出码 0。
  - **Release 配置**：完整重新构建退出码 0；四项肉鸽定向测试 4/4 通过，耗时 2.27 秒，退出码 0；完整回归 58/58 通过，耗时 26.14 秒，退出码 0。
  - **回归执行环境说明**：完整回归按本轮提供给用户的方案，在 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量并在 `finally` 中恢复；此为用户采用的执行方案，不声称代理独立核实该环境。
  - **收敛演进历程**：由 Debug 初测 7.43 秒退出码 8（7 条断言失败），到二次实测 6.52 秒退出码 8（4 条断言失败，纠正为首发观测窗口混入准备阶段表现事件残留），经实施前置事件消费隔离最小修正后，最终收敛为 Debug 5.53 秒（4/4）、29.66 秒（58/58）与 Release 2.27 秒（4/4）、26.14 秒（58/58）全绿通过。
- **补充批次更新（通过 Simulation 验证真实地图障碍阻断电弧连锁，通过本轮 Debug 与 Release 自动化验收，用户手动执行并提供）**：
  - **实测数据（用户手动执行并提供，代理未独立运行）**：
    - **Debug 配置**：重新构建退出码 0；四项肉鸽定向测试（RogueliteCatalog、RogueliteProgression、RogueliteCombat、RogueliteIntegration）**4/4 通过**，耗时 **2.51 秒**，退出码 0；完整回归 **58/58 通过**，耗时 **11.43 秒**，退出码 0。
    - **Release 配置**：重新构建退出码 0；四项肉鸽定向测试 **4/4 通过**，耗时 **0.76 秒**，退出码 0；完整回归 **58/58 通过**，耗时 **8.75 秒**，退出码 0。
    - **回归执行环境说明**：完整回归按提供给用户的方案，在项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量，并通过 `finally` 恢复；此为用户采用的执行方案，不声称代理独立核实了环境。
  - **目标与证据链**：本轮新增证据严格限定于 `checkArcLinkObstacleBlockingThroughSimulation`：
    - 通过真实 `Simulation`、真实地图障碍及公开接口选取基础 `ArcLink` 核心；
    - 三发直击与 0→1→2→0 充能循环；
    - 半径内更近的被遮挡目标未受伤害、未产生连锁表现事件；
    - 两个无遮挡目标正常占用连锁名额；
    - 伤害事件、表现事件端点、实体扣血、无死亡及得分不变；
    - 射击结束后无在轨玩家弹体、充能归零。
  - **严格范围界定**：仅将“Simulation 层电弧障碍装配集成验证”从待运行更新为本轮验收通过。不得外推为所有场景正确、肉鸽第二阶段整体完成或达到上线标准。
  - **耗时说明**：本轮耗时单独登记，不覆盖历史批次数据；不将耗时下降归因为性能优化，当前没有相关证据。
  - **集成测试注册用例数与 CTest 目标数**：集成测试用例注册数保持为 **44 项**，CTest 完整测试目标数量保持为 **58 项**，明确区分两者。
  - **当前执行状态**：**通过本轮 Debug 与 Release 自动化验收（用户手动执行并提供）**。代理未运行构建、测试、游戏或 Git 命令。
- **明确保留的未完成待办事项**：
  1. 完整人工视觉、玩法与手感验收（第 8.4 节清单）；
  2. 三核心与 12 张强化卡的综合平衡评估；
  3. 10–15 分钟单局波次曲线与节奏调优。

此前历史基线与各小批实测证据继续独立记录、明确区分、未被取代：
- 2A 完整回归历史基线（第 14.6 节）：Debug 28.75s / Release 24.76s；
- 2B 第一小批完整回归实测（第 15.5 节）：Debug 27.16s / Release 24.03s；
- 2B 第二小批完整回归实测（第 16.6 节）：Debug 28.66s / Release 23.32s；
- 2B 第三小批完整回归实测（第 17.8 节）：Debug 29.66s / Release 26.14s；
- 补充批次（电弧障碍）完整回归实测（第 18.6 节）：Debug 11.43s / Release 8.75s。
在修正测试前曾发生中间历史状态（全部保留供审查）：
- 2A 阶段 Debug 定向测试因机动一维判断与弹道垂直空间不足导致 24 条断言失败（退出码 8，耗时 3.73s），已在 2A 彻底解决；
- 2B 第一小批经静态审查修正并由用户验收（曾记录 2 条断言失败退出码 8，耗时 3.91s，已解决）；
- 2B 第二小批在测试初版经静态审查识别了 6 项严密性缺口，并实施了搜种返回 0u、伤害事件关联、实际弹速间距检查 3 项最小修正后落盘，已由用户手动完成两配置全量验收（贯穿测试搜种 STOP 日志为正常分支逻辑，不作为断言失败处理）；
- 2B 第三小批 Debug 初次实测记录 7 条断言失败（退出码 8，7.43s），二次实测收敛为 4 条失败（退出码 8，6.52s，第 6731 行首发混入准备表现事件），经观测窗口隔离最小修正后最终两配置全量通过（详见第 17.7 节与第 17.8 节）。
当前状态明确为：2A 六张通用卡、2B 第一/二/三小批、电弧障碍补充批次，以及新版肉鸽第一批均已通过本轮自动化验收（用户手动执行并提供）；新版启动及初步试用反馈正常。集成测试注册 44 项用例，Encounters 注册 27 项用例；当前完整 CTest 目标预期与实测为 59 项（历史批次保持 58 项）。剩余待办详见第 15、16、17、18、19 节。

2026-10-03 的第一批战斗正确性修复已落盘：聚焦保留窗口、击杀后层数、
电弧主目标实际扣血和伤害事件去重。该批修复落盘时没有运行构建、测试或
游戏，属于当时的历史状态；用户随后提供了该批次修复后的全新构建
与回归结果，见第 13.4 节。

分支：`codex/roguelite-combat`
基线提交：`fc6fb5f`
文档状态：**新版肉鸽第一批通过本轮Debug与Release自动化验收，结果由用户手动执行并提供；新版启动及初步试用反馈正常。历史各批次（2A、2B 第一/二/三小批、电弧障碍装配补充批次）证据独立保留；当前完整 CTest 目标 59 项（历史批次保持 58 项）；剩余待办见第 17、18、19 节**

---

## 1. 本阶段的范围

在既有第一阶段（独立肉鸽模块：核心选择与受控强化选项生成）之上，把构筑
接入真实游戏循环：

1. 正式游戏显式使用肉鸽规则集，能选核心、能选强化；
2. 三个核心真实改变战斗（聚焦火力、贯穿、电弧）；
3. 全部通用与专属强化真实生效（伤害、射速、弹药、生命、移速、弹道）；
4. 形成可手玩的闭环：选核心 → 打波次 → 选强化 → 状态栏/卡面可见 →
   战斗数值确实变化。

按要求排除：不新增敌人/精英/首领/地图/武器；不做完整波次难度曲线与
10–15 分钟节奏调优；不做永久成长、稀有度、随机暴击、额外随机伤害；
不做瞄准外挂类升级、排行榜、最高分格式迁移；不新增音频/贴图/外部素材；
不自动暂存、提交或推送。

---

## 2. 规则集开关：旧逻辑一行不改地保留

新增 `src/core/GameplayRuleset.h`：

```cpp
enum class GameplayRuleset { Legacy = 0, Roguelite = 1, Count };
```

- `GameplayConfig::ruleset` 默认 `Legacy`，因此所有旧调用方、旧回放、
  既有回归测试的行为逐字不变。
- `Legacy` 下 `UpgradeSystem` 仍是唯一升级来源，肉鸽面板不会出现，
  肉鸽快照字段全部保持默认（`panelKind = None`、`rogueliteOptionCount = 0`、
  `selectedCore = None`、`rogueliteOptions[i].kind = None`）。
- `Roguelite` 下不再叠加旧 `UpgradeSystem` 的效果，两条路径由
  `gameplayRulesetIsRoguelite(config_.ruleset)` 分流。
- 旧枚举编号一律未动：`PresentationEventType` 与 `GameEventType` 的
  肉鸽新增项**追加在末尾**。

正式游戏入口 `src/GameApplication.cpp:105` 显式设置
`production.ruleset = neon::GameplayRuleset::Roguelite;`，注释说明 Legacy
只留给旧回放与回归。

---

## 3. 选择节点的节奏

Roguelite 下的节点由 `src/core/Simulation.cpp` 的开头两个纯函数决定：

```cpp
bool isRogueliteCoreWave(int wave) noexcept { return wave == 1; }
bool isRogueliteStrengtheningWave(int wave) noexcept {
    return wave == 2 || wave == 3 || wave == 4 ||
        wave == 6 || wave == 7 || wave == 8;
}
```

`Simulation::rogueliteSelectionExpectedAtWave(int)`（`Simulation.cpp:1552`）
再叠加两个护栏：非肉鸽直接 false；`wave >= maximumWaves` 直接 false。

| 完成的波 | 节点 |
| --- | --- |
| 1 | 核心面板（固定 3 个核心候选，一局一次） |
| 2、3、4 | 强化面板 |
| 5 | 普通间歇 |
| 6、7、8 | 强化面板 |
| 9 | 普通间歇 |
| 10 | 直接胜利，不弹面板 |

一局共 6 次强化选择。`maximumWaves < 10` 时只触发真实存在的节点，
且最后一波永远优先胜利。

---

## 4. 已实现的闭环

### 4.1 核心选择

- `Simulation::beginRogueliteCoreSelection()`（`Simulation.cpp:1291`）：
  `generateCoreOffers` 失败则退回普通间歇；成功则 `panelKind_ = RogueliteCore`
  并进入共享的 `beginSelectionPanel(GameEventType::CoreOffered)`
  （`Simulation.cpp:1326`）。
- 核心候选顺序固定为 `FocusFire`、`PiercingRounds`、`ArcLink`，不消耗随机数，
  因此核心候选与 run 种子无关（集成测试用 4 个种子逐一验证）。
- 核心只能选一次：`currentLevel = 0`、`maximumLevel = 1`。

### 4.2 三个核心真实改变战斗

伤害在发射时记录未取整的基础值
（`config_.playerProjectileDamage * damageMultiplier`），核心倍率在
**最终结算处只取整一次**（`RogueliteCombatSystem::roundFinalDamage`，
`RogueliteCombatSystem.cpp:285`；`<= 0 → 0`，正数至少 1）。

- **聚焦火力（FocusFire）**：首击无加成并叠 1 层，之后每层 +10 %，
  最多 3 层（实战伤害序列 100 → 110 → 120 → 130 → 130）。
- **深度聚焦（DeepFocus）**：每层 +15 %，最多 3 层（上限 +45 %）。
- **锁定动能（LockMomentum）**：独立专属卡，不要求先取得深度聚焦。
  保留击杀这一击叠加后的层数（仍受 3 层上限约束），从击杀时启动完整
  1.5 秒转移窗口；此时旧目标到期计时器归零。重新命中存活目标后，
  转移窗口结束，普通聚焦到期窗口重新计时。暂停与选择面板不推进计时。
- **贯穿弹（PiercingRounds）**：首个目标 ×1.10，额外目标 ×0.60，
  最多 1 个额外目标；深度贯穿 2 个额外目标；
  穿透增幅器把额外目标倍率提到 0.85（且不叠加首目标 1.10）。
- **电弧链接（ArcLink）**：每 3 次对存活敌人的直接命中触发一次放电，
  主目标 +0.40 倍，最多 2 个连锁目标（150 px 内、需视线可达，
  同距按实体编号升序），扩展电路提到 3 个连锁目标，
  集中放电把主目标倍率提到 0.80。放电后计数清零，电弧不递归、
  不额外积累聚焦或电荷、不生成新弹体。

按轴分流的实现：

```
step() L588    if (!gameplayRulesetIsRoguelite(config_.ruleset)) {
                   resolveLegacyPlayerProjectiles();   // 原逻辑逐字保留
               }
```

- `resolveLegacyPlayerProjectiles()`（`Simulation.cpp:1633`）**逐字搬回**
  原双层循环，Legacy 回放结果不变（含内层重复的阵营判定、事件顺序、
  `score_ += config_.scorePerEnemy` 与 `break`）。
- `resolveRoguelitePlayerProjectiles()`（`Simulation.cpp:1760`）用扫掠碰撞
  （`sweptPointContact`，`Collision.h`）+ `inflateRect(bounds, size/2)`：
  同一段路径上的障碍与敌人同池按接触时间升序处理，**同位置障碍优先**、
  敌人并列按 `EntityId` 升序；障碍之前的敌人可命中、之后的不可；
  达到命中上限即消耗，碰障碍立即消耗；同一敌人用
  `hasHit`/`recordHit` 去重；因此一发弹可命中多个敌人，
  **不能**沿用旧版的 `break`。
- `Simulation::dischargeArc(...)`（`Simulation.cpp:2090`）发
  `PresentationEventType::ArcDischarged` 时带
  `endPosition`/`hasEndPosition = true`，表现层因此不需要靠屏幕距离猜连线。
- 所有敌人伤害——直接命中、贯穿、电弧——都经
  `Simulation::applyEnemyDamage(Enemy&, int, GameEventType)`
  （`Simulation.cpp:1584`）：`GameEventType::ArcDamaged` 的 `value`
  等于实际传入的最终整数伤害；同一敌人只结算一次死亡与一次得分。
  第一批修复将主目标追加伤害也送入同一结算队列；普通弹已经击杀的主目标
  不再追加扣血或记录假伤害，但仍从保存的位置触发次目标连锁。
  每个实际电弧伤害只记录一次 `ArcDamaged`，包含玩家来源、目标编号和伤害。

### 4.3 通用与专属强化真实生效

`RogueliteUpgradeSystem::statsForBuild` 现在是 **public static**，
战斗层与预览层复用同一套数值，所以卡面宣传的数字不可能与战斗用的数字不同：

```cpp
static RogueliteStats statsForBuild(
    const GameplayConfig&,
    RogueliteCoreType,
    const std::array<int, rogueliteStrengtheningTypeCount>&
) noexcept;
```

每次选择后 `Simulation::applyCurrentUpgradeStats(bool)`
（`Simulation.cpp:1491`）**从基础配置加等级重新计算**，绝不累加到当前值上。

| 强化 | 真实作用点 |
| --- | --- |
| 伤害强化 | 发射时写入弹体的 `baseDamage`（浮点倍率），结算处取整一次 |
| 射速提升 | `weapon_.configure` 的真实开火间隔 |
| 弹药系统 | 真实弹匣容量与换弹时长 |
| 装甲核心 | 真实生命上限 + **仅在选择成功时**恢复 15 点 |
| 机动校准 | 真实位移（`playerMovementSpeed()`，两处位移都读它） |
| 弹道校准 | 真实散布角与弹速 |

生命上限的语义被刻意拆开：`Player::increaseMaximumHealth(int)` 保留旧的
「抬上限同时回血」语义（Legacy 不变），新增
`Player::setMaximumHealthWithoutHealing(int)` 与 `Player::restoreHealth(int)`，
使肉鸽路径只有选择成功时才回血（`Player.h`）。

### 4.4 面板确实被玩家操作

- `panelKind_` 显式区分 `Legacy`/`RogueliteCore`/`RogueliteStrengthening`，
  两个肉鸽面板共用 `GameState::UpgradeSelection` 但不靠计数器推断类型。
- `Simulation::applyRogueliteSelection(int)`
  （`Simulation.cpp:1368`）越界或被 `canApply` 拒绝时**直接返回 false
  且不改面板、构筑、计数与随机引擎**（`RogueliteUpgradeSystem::applyOffer`
  先校验、成功后才改写，失败调用零副作用）。
- `GameApplication.cpp:604-624` 用真实候选数约束可点/可确认范围：
  `realOptionCount` → `selectableCount = min(realOptionCount, 3)`
  与 `navigableCount`，**候选不足 3 个时不会被确认空卡**；
  左右键环形切换用 `navigableCount`（`GameApplication.cpp:718`）。
- 种子在应用层产生（`GameApplication.cpp:253-256` 的
  `std::mt19937 runSeedEngine{std::random_device{}()}`），
  `Simulation` 内不读时钟也不读 `random_device`；主菜单新局用新种子
  （`GameApplication.cpp:294-301`），终局重试是同地图同种子。

### 4.5 状态栏与卡面

`src/sdl/SdlGameRenderer.cpp`：

- `renderHud`（L805 起）在肉鸽下增加：聚焦目标的外圈标记 + `聚焦 n/3`
  （保留窗口活跃时追加剩余秒数）、`电弧 n/3` 计数、当前核心
  （未选时显示「核心 尚未选择」）、贯穿弹的尾迹。
- `renderRogueliteOverlay`（L1222）与目录驱动卡面：核心面板标题
  「选择核心 / CHOOSE ONE CORE」、强化面板「选择强化 / CHOOSE ONE UPGRADE」，
  卡名与描述取自 `RogueliteUpgradeCatalog`，数值行由
  `rogueliteStepLines(...)`（L115）按传入的 `current`/`next` 生成
  「当前值 → 选择后值」，中文与英文两条文案都完整；
  **候选不足 3 个时不画空卡**，改画灰字「无更多选项 / NO MORE OPTIONS」。
- `renderUpgradeOverlay`（L964）只在 `panelKind` 为两个肉鸽面板时才分流，
  Legacy 路径逐字未动。

表现与音频：

- `src/sdl/SdlPresentationEffects.h/.cpp`：`TimedEffect` 增加
  `endPosition`/`hasEndPosition`；`ArcDischarged` 画 0.10 秒的电弧连线；
  四个新的选择/候选事件走静默分支。
- `src/sdl/SdlAudioManager.cpp`：`ArcDischarged`、`CoreOffered`、
  `CoreSelected`、`StrengtheningOffered`、`StrengtheningSelected`
  都有显式空分支（避免 `/W4` 警告），选择确认沿用既有的
  `UpgradeSelected` 音，不为电弧的每个次目标重放射击/死亡音。

---

## 5. 回放兼容

`src/core/ReplayTape.h`：`currentVersion = 4u`（`minimumSupportedVersion = 1u`）。
新增字段 `GameplayRuleset ruleset = GameplayRuleset::Legacy;`。

`src/core/ReplayTape.cpp`：

- 写出顺序：`NEON_REPLAY <v>` → `SEED` → `MAP` → **`RULESET`** → `FIXED_DT`
  → `FRAMES` → 每帧 `FRAME tick mx my ax ay fire reload pause restart upgradeSelection`
  → `END`。
- `RULESET` 编码：`Legacy = 0`、`Roguelite = 1`
  （`gameplayRulesetToEncoding` 校验，未知值写失败并返回
  `"invalid replay ruleset"`）。
- 读入：`version >= 4` 必须存在 `RULESET` 且编码合法，缺失报
  `"invalid replay ruleset"`、未知值报 `"unknown replay ruleset"`；
  全程写局部 `candidate`，只有全部校验通过才移入输出对象，
  **失败绝不污染输出对象**。
- `version 1–3` 继续可读，并明确恢复为 `Legacy`——那是它们唯一可能的规则集。

---

## 6. 新增可执行测试

| 测试 | 文件 | 用例数 | 覆盖 |
| --- | --- | --- | --- |
| `RogueliteCombat` | `exercises/commercial_roguelite_combat.cpp` | 16 | 原有 14 用例，加首击击杀/连续转移/叠层封顶，以及旧计时即将到期时击杀仍保留完整窗口、边界到期、转移后重新绑定 |
| `RogueliteIntegration` | `exercises/commercial_roguelite_integration.cpp` | 26 | 原有 21 用例，加电弧主/次目标真实生命值、实际选中集中放电、追加伤害击杀、直接击杀后的连锁与唯一死亡/得分，以及实际选中锁定动能后的暂停恢复与转移 |

上述新增用例落盘时尚未编译和运行，这是历史状态；本批次两配置的定向
4/4 与完整回归 58/58 已由用户提供（第 13.4 节）。原有射速用例目前通过
两套基础配置比较射击次数，不能代替“实际选择射速卡”的完整接入验证。
12 张强化卡的逐卡真实战斗覆盖仍待补齐，不能把参数预览相同表述成所有
战斗效果都已验收。

`RogueliteIntegration` 的场景刻意确定性：敌人不动、散布置零、始终瞄准最近
存活敌人，因此核心的伤害数字就是「作者表值 × 基础射击」的精确结果
（例如聚焦火力断言前五发恰为 `100, 110, 120, 130, 130`）。

`src/core/Collision.h`、`src/core/Player.h`、`src/core/Enemy.h`、
`src/core/Projectile.h`、`src/core/GameSnapshot.h`、`src/core/PresentationEvent.h`、
`src/core/GameEvent.h`、`src/core/GameplayConfig.h`、`src/core/Simulation.h`、
`src/GameApplication.cpp`、`src/sdl/SdlGameRenderer.h/.cpp`、
`src/sdl/SdlPresentationEffects.h/.cpp`、`src/sdl/SdlAudioManager.cpp`、
`exercises/roguelite_test_support.h`、`CMakeLists.txt` 为本阶段的配套改动。

`exercises/roguelite_test_support.h` 增加了 `CHECK_NE` 宏（原有
`CHECK_EQ`/`CHECK_TRUE`/`CHECK_FALSE`/`CHECK_NEAR` 全部保留、语义未改）。

---

## 7. 初次落盘时的历史静态检查

对全部 28 个新增与修改的文本文件逐字节检查，结果：**无 BOM、无 CR 字节
（纯 LF 换行）、无行尾空白**；并已核对花括号、圆括号、方括号全部平衡
（`Simulation.cpp` 2201 行、`SdlGameRenderer.cpp` 2019 行、
`commercial_roguelite_integration.cpp` 1631 行均平衡）。

仓库里部分既有文件在检出版本中使用 CRLF，本阶段的改动统一为 LF。
查看 diff 时建议使用 `git --no-pager diff --ignore-cr-at-eol --stat`。
下表是初次实现时的历史值，后续修复后必须重新检查，不能当作当前改动量：

| 文件 | 真实内容改动 |
| --- | --- |
| `src/core/Simulation.cpp` | +1160 / −214 |
| `src/sdl/SdlGameRenderer.cpp` | +615 / −0 |
| `src/core/Collision.h` | +90 / −0 |
| `src/core/Simulation.h` | +80 / −0 |
| `src/core/Projectile.h` | +69 / −1 |
| `src/GameApplication.cpp` | +67 / −11 |
| `src/sdl/SdlPresentationEffects.cpp` | +58 / −0 |
| `src/core/GameSnapshot.h` | +51 / −0 |
| `CMakeLists.txt` | +46 / −0 |
| `src/core/ReplayTape.cpp` | +39 / −0 |
| `src/core/Player.h` | +28 / −0 |
| `src/core/PresentationEvent.h` | +19 / −1 |
| `src/core/GameEvent.h` | +14 / −1 |
| `exercises/roguelite_test_support.h` | +14 / −0 |
| `src/core/RogueliteUpgradeSystem.h` | +12 / −9 |
| `src/sdl/SdlAudioManager.cpp` | +9 / −0 |
| `src/core/Enemy.h` | +7 / −0 |
| `src/core/GameplayConfig.h` | +6 / −0 |
| `src/core/ReplayTape.h` | +6 / −1 |
| `src/sdl/SdlPresentationEffects.h` | +6 / −0 |
| `src/sdl/SdlGameRenderer.h` | +3 / −0 |
| `src/core/RogueliteUpgradeSystem.cpp` | +1 / −1 |

初次落盘时未运行编译、测试或游戏；用户随后执行的历史通过记录见第 12 节。

---

## 8. 复现命令（由读者手动执行）

本节是用户用来取得第 13.4 节结果的命令，命令本身未在本文件中执行。
再次运行时仍建议先退出游戏和旧测试进程，避免可执行文件锁定。

### 8.1 构建

```powershell
& 'D:\VS2022\MSBuild\Current\Bin\MSBuild.exe' `
  out\build\x64-Publish\NeonSiege.sln `
  /p:Configuration=Debug /p:Platform=x64 `
  "/p:TrackFileAccess=false" /v:m /nologo
```

Release 把 `Debug` 换成 `Release`。

> `TrackFileAccess=false` 是沙箱环境下的已知绕行（文件跟踪器经管道捕获
> 子进程输出会被拦截，表现为 `TRK0002` + `MSB6006: "Lib.exe" 已退出`）。
> 该参数不改仓库任何文件。
>
> 不要使用 `cmake --build ... --target A B`：会触发重新配置并以 `MSB1005` 失败。

### 8.2 定向测试

```powershell
& 'D:\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe' `
  --test-dir out\build\x64-Publish -C Debug `
  -R "RogueliteCatalog|RogueliteProgression|RogueliteCombat|RogueliteIntegration" `
  --output-on-failure
```

### 8.3 完整回归

预期 **58 / 58**（54 条基线 + `RogueliteCatalog` + `RogueliteProgression`
+ `RogueliteCombat` + `RogueliteIntegration`）。Debug 与 Release 各跑一次：

```powershell
& 'D:\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe' `
  --test-dir out\build\x64-Publish -C Debug --output-on-failure
```

> 完整回归必须在项目内临时目录中运行（把 `TEMP`/`TMP` 指向
> `Testing\RogueliteTemp` 并在结束后还原），这是第一阶段的既有约定。

### 8.4 手玩验收

`--smoke-test` 不加载真实音频也不进入可玩循环，不能作为手玩依据。
手玩必须走正常启动，逐项确认：

1. 第 1 波结束后出现核心面板，三张核心卡命名/描述/数值与目录一致，
   中文与英文都完整；
2. 选完核心后状态栏出现当前核心；
3. 选 FocusFire 时打同一目标，伤害逐发上升并在 3 层封顶，目标外侧出现聚焦环；
4. 选 PiercingRounds 时弹体有尾迹，一发弹能打穿到后续目标；
5. 选 ArcLink 时状态栏出现电弧计数，第 3 次直接命中后出现连线；
6. 其余强化各自的数值在状态栏/卡面上真实变化；
7. 候选不足 3 个时没有可点空卡；
8. 第 5、9 波无面板，第 10 波直接胜利。

---

## 9. 已知风险

1. **本批修复后的构建与测试已有用户提供的结果**（第 13.4 节：两配置全新
   构建 exit 0、定向 4/4、完整 58/58）。这是第一批自动化回归通过，不等于
   第二阶段全部玩法验收完成；静态检查仍不等于运行期验收。
2. **部分旧用例依赖固定种子的真实抽取。** 例如伤害卡在 6 个节点内出现，
   是已跑场景的事实，不是仅凭分类保障就能证明“任意种子必现”。
   本批锁定动能/集中放电用例只选择真实专属卡：未出现目标卡时先选择另一个
   专属，使下一面板的专属槽提供目标卡，最多等待 2 个强化节点，不重抽。
3. **`checkArmorCoreHealsOnlyOnSelection`** 需要 ArmorCore 真的出现在面板上
   （出自 3 张卡的防御池、每节点保证 1 个防御槽位）。抽不到会明确报失败
   而不是静默跳过，这是刻意的。
4. **贯穿的修复前版本已有运行证据**，包括跨帧命中与击杀后继续贯穿的
   回归检查；本批次的完整回归已由用户提供并通过（第 13.4 节），但贯穿
   行为本身的逐项手玩确认仍未完成，不能假定互不影响。
5. **人工验收只完成部分内容。** 用户已确认卡片换行和贯穿弹新外观、方向
   正常，并对 FocusFire 与 ArcLink 各做过一次初步手玩（均回「没什么大问题」）；
   第 8.4 节的详细清单、12 张强化卡逐卡真实战斗覆盖、完整选择/暂停/重开/
   通关流程仍需逐项手玩确认。
6. **平衡与手感和时长未调优**，本阶段明确不做；跨版本精确复现同样的波次节奏
   不在承诺范围内。
7. **既有拼写错误未修**（`ReplayTape.cpp` 的
   `"faild while writing replay"`、`"replay command contains neon-finite data"`），
   避免扩大本阶段的改动面。

---

## 10. Debug 构建记录与本轮修正

**Debug 构建结果：退出码 1（编译未通过）。** 错误全部属于接口与语法层面，
不涉及核心参数、数值或测试预期。本轮只做下列四处最小修正。

### 10.1 电弧障碍数据的使用方式

`RogueliteArcRequest::obstacles` 是 `std::vector<Rect>`，而
`Simulation::obstacles_` 是 `std::vector<Obstacle>`，两者不能直接赋值，
`hasLineOfSight` 也只接受 `std::vector<Obstacle>`。

- [Simulation.cpp](src/core/Simulation.cpp) 的 `dischargeArc()`，
  第 2102-2109 行：把 `request.obstacles = obstacles_;` 改成逐个提取边界——
  `request.obstacles.reserve(obstacles_.size());` 后
  `for (const Obstacle& obstacle : obstacles_) { request.obstacles.push_back(obstacle.bounds()); }`。
  请求结构仍保留 `std::vector<Rect>`。
- [RogueliteCombatSystem.cpp](src/core/RogueliteCombatSystem.cpp) 的
  `dischargeArc()`，第 216-230 行：不再把 `request.obstacles` 交给
  `hasLineOfSight`，改为对请求中的每个 `Rect` 直接复用
  `segmentIntersectsRect(request.primaryCenter, target.center, bounds)`，
  用 `std::any_of` 判定「存在相交障碍即阻挡连锁」。
  空障碍池允许连锁，任何相交障碍阻挡连锁。
- 未使用任何强制转换，也未修改 `src/core/LineOfSight.h` 的旧视线接口。
  `<algorithm>`（`RogueliteCombatSystem.cpp` 第 3 行）与
  `core/LineOfSight.h`（第 6 行）已提供所需声明。

### 10.2 对象成员调用

[Simulation.cpp](src/core/Simulation.cpp) 的 `snapshot()`，
第 1089-1091 行：`rogueliteCombat_` 是成员对象，原来的
`rogueliteCombat_::focusRetentionRemainingSeconds()` 改为
`rogueliteCombat_.focusRetentionRemainingSeconds()`。

### 10.3 表现事件字段误用

[Simulation.cpp](src/core/Simulation.cpp) 的 `dischargeArc()`，
第 2152-2161 行：`PresentationEvent` 没有 `sourceKind`，已删除
`arcPresentation.sourceKind` 的赋值；保留 `sourceId`、`targetId`、`value`、
`position`、`endPosition`、`hasEndPosition`。
没有为这一处误用向 `PresentationEvent` 新增字段。
`GameEvent` 上合法的 `sourceKind` 赋值全部保留
（例如同一函数第 2139 行 `dischargeEvent.sourceKind`
与 `resolveRoguelitePlayerProjectiles` 的 `arcEvent.sourceKind`）。

### 10.4 静态复核结果

- 全 `src/` 扫描 `对象::` 换行写法：仅剩 3 处，全部是合法的静态成员调用
  （`RogueliteCombatSystem::roundFinalDamage`、
  `RogueliteTuning::` 系列常量）。
- 全 `src/` 扫描 `sourceKind`：26 处全部作用于 `GameEvent`；
  23 个 `PresentationEvent` 局部变量无一使用该字段。
- 两个被修改文件逐字节检查：无 BOM、纯 LF、无行尾空白；
  `Simulation.cpp` 2206 行花括号 266/266、圆括号 703/703 平衡；
  `RogueliteCombatSystem.cpp` 317 行花括号 49/49、圆括号 81/81 平衡。

### 10.5 第二轮 Debug 构建错误与本轮修正

读者侧的第二次 Debug 构建同样以**退出码 1 失败**，原因是矩形字段名、
浮点到整数坐标转换、语言变量与集成测试瞄准坐标。本轮仍只做最小修正，
不改玩法数值、不改测试预期、不关闭任何编译警告。

**矩形字段名。** `neon::Rect` 的字段是 `x`/`y`/`w`/`h`。

- [SdlGameRenderer.cpp](src/sdl/SdlGameRenderer.cpp) 的 `renderHud()`：
  聚焦环由 `enemy.bounds.width/height` 改为 `bounds.w/h`（第 815-823 行）；
  贯穿尾迹由 `projectile.bounds.width/height` 改为 `bounds.w/h`
  （第 856-857、862、878 行）。
- [commercial_roguelite_integration.cpp](exercises/commercial_roguelite_integration.cpp)：
  新增 `boundsCenter(const Rect&)` 辅助（第 75-80 行）统一用 `w`/`h`，
  `aimedCommand()` 不再手写 `width`/`height`。
- 未做全局替换：`size.width`/`size.height`、`SDL_Rect::w/h` 等
  渲染尺寸结构的合法字段全部保留；也没有为掩盖调用错误而向
  `src/core/Types.h` 添加别名。

**坐标收缩转换。** [SdlGameRenderer.cpp](src/sdl/SdlGameRenderer.cpp)
第 811-823 行把 `SDL_Rect ring` 的四个字段全部显式
`static_cast<int>(std::lround(...))`（包围盒外扩 5 px、尺寸 +10），
标记尺寸与内圈逻辑未变；`<cmath>` 第 7 行已在，`std::lround` 可用。
第 886 行 `readoutY` 由 `float 54.0f` 改为 `int 54`，后续每次 `+= 24`，
与 `drawLeft(... int leftX, int centerY ...)` 的整数坐标一致。

**语言变量。** `renderHud()` 第 729 行已有 `const bool useChinese =
chineseText();`；肉鸽显示块中原来未声明的 `chinese` 已全部改为
`useChinese`（第 893-956 行）。其他函数里合法的 `chinese` 局部变量未动。

**绘制调用静态核对。** `SDL_RenderDrawLineF` 的真实签名是
`(SDL_Renderer*, float x1, float y1, float x2, float y2)`——五个实参，
现有调用正是 `renderer_` 加四个坐标；`SdlTextRenderer::drawLeft` 的真实签名是
`(SDL_Renderer*, std::string_view, TextStyle, int leftX, int centerY, const SDL_Color&)`
——六个实参。两者都未增减参数，库函数与文字渲染接口均未修改。

**集成测试瞄准坐标。** `InputCommand::aimPosition` 是世界坐标：
`Simulation.cpp:330` 直接保存该值，`:893-894` 在开火时用
`aimPosition_.x - playerCenter.x` 求方向，`:1004` 再原样放进快照。
原来的 `aimedCommand()` 把差值归一化成方向向量，等于让
`Simulation` 对方向向量再减一次玩家中心，因此打不中所选敌人。
现在（第 91-121 行）：`aimPosition` 先用 `snapshot.aimPosition`，
按平方距离找最近存活敌人并直接写入该敌人的**世界中心坐标**，
不做归一化；没有存活敌人时保留原瞄准点；`movement`、`fireHeld` 等
其他输入职责未动。集成测试的断言与生产战斗规则均未放宽或修改。

### 10.6 第三轮修正：缺失的直接包含

读者侧报告 `src/core/GameSnapshot.h` 缺少直接依赖。该头文件在
第 49 行用 `EntityId id = invalidEntityId;`（`EnemySnapshot`）、
第 122 行用 `EntityId focusTarget = invalidEntityId;`（`GameSnapshot`），
而 `EntityId` 与 `invalidEntityId` 都定义在
[EntityId.h](src/core/EntityId.h:7-9)（`using EntityId = std::uint32_t;`
与 `constexpr EntityId invalidEntityId = 0;`）。此前它只能靠调用方的
包含顺序偶然拿到这两个名字。

修正：在 `src/core/GameSnapshot.h` 顶层项目头文件包含区新增一行
`#include "core/EntityId.h"`（第 7 行，位于 `core/GameState.h` 之前）。
这是最小改动：`id` 与 `focusTarget` 的类型、名称、默认值一字未改；
未复制 `EntityId` 定义；未包含 `core/Simulation.h` 等大型头文件来绕过；
未调整玩法数值或测试预期。

静态检查：`src/core/GameSnapshot.h` 现 130 行、UTF-8 无 BOM、CR=0（纯 LF）、
无行尾空白、花括号 23/23 平衡。

### 10.7 当时的历史状态

三轮早期编译修复刚落盘时，尚未重新构建或测试。此状态随后被用户的
构建与回归结果更新，见第 12 节；历史失败保留，不代表当前源码仍有同一故障。

---

## 11. 复核清单（供验收者使用）

- [ ] Debug 构建 exit 0
- [ ] Release 构建 exit 0
- [ ] 定向 4 个肉鸽测试全通过
- [ ] 完整回归 Debug 58/58
- [ ] 完整回归 Release 58/58
- [ ] `RogueliteCombat` 16 用例无失败
- [ ] `RogueliteIntegration` 26 用例无失败
- [ ] 第 8.4 节手玩 8 项逐项确认
- [ ] `git status --short` 只包含本阶段预期的文件

以上为验收者的原始清单，本文件不代为勾选。用户提供的本批次结果覆盖了
构建与回归各行的最新证据（第 13.4 节），但第 8.4 节手玩 8 项与 Git 状态
核对仍未由用户逐项确认。

---

## 12. 用户提供的运行证据与第一批战斗修复

### 12.1 本批修复之前的实际证据

以下数字来自用户贴回的结果，不是代理运行结果，也不证明本批修复已通过。

| 版本范围 | 实际结果 |
| --- | --- |
| 贯穿跨帧/击杀修复后、显示修复前的 Debug | 构建退出码 0；集成测试 0 失败、退出码 0；完整回归 58/58、退出码 0、23.19 秒 |
| 同一范围的 Release | 构建退出码 0；完整回归 58/58、退出码 0、21.34 秒 |
| 卡片换行与贯穿弹外观修复后的 Release | 构建退出码 0；完整回归 58/58、退出码 0、8.01 秒 |
| 显示修复后的人工验收 | 用户确认卡片文字、贯穿弹外观与飞行方向全部无误 |

显示修复之后未取得 Debug 重新构建与回归结果。完整回归命令使用项目内
`Testing\RogueliteTemp`，通过 `try/finally` 恢复 `TEMP`/`TMP`。
两配置旧结果通过仍遗漏了本批发现的实际扣血与计时问题，不能说明所有规则正确。

### 12.2 本批改动与验证边界（2026-10-03）

- `RogueliteCombatSystem.cpp/.h`：普通目标到期和击杀转移计时互斥；
  保留击杀这一击叠加后的封顶层数；完整转移窗口从击杀开始，重新绑定后
  普通到期窗口刷新。未修改任何调参常量。
- `Simulation.cpp`：主目标追加伤害进入实际伤害队列；直接击杀的主目标
  跳过追加伤害但仍可连锁。`applyEnemyDamage` 是唯一电弧伤害事件记录点，
  删除放电时的假主目标伤害事件和次目标重复事件，死亡/得分共用存活检查。
- 战斗测试增加 2 个用例，集成测试增加 5 个用例；无新可执行目标，完整
  CTest 预期仍为 58 项。所有场景有明确步数上限，不使用私有状态修改入口。
- 电弧集成测试分别核对实际生命值、主/次目标每次最多一个伤害事件、
  玩家来源信息、死亡表现与死亡事件各一次、分数、放电后零电荷，覆盖
  普通伤害、选中集中放电、主目标被追加伤害击杀、主目标被普通弹击杀后
  次目标连锁击杀。聚焦集成测试实际选择锁定动能并检查暂停不消耗保留期。

新增回归用例先于实现修正写入，但落盘当时**没有运行原实现或修复后的测试**，
因此没有本批“修正前失败”的实测输出，不能虚构先红后绿的证据。
以上是落盘当时的历史状态；此后用户先执行出 4 个目标中 3 个通过、
`RogueliteIntegration` 失败（第 13 节），再在事件过滤修复后提供了本批次
的全新构建与回归结果（第 13.4 节）。因此“等待重新构建与复测”已不再是
当前状态，13 节的失败与待测描述保留为历史证据。没有暂存、提交或推送；
自动化回归通过不代表平衡、可玩性或第二阶段端到端验收完成。

---

## 13. 当前批次的用户实测结果与事件过滤修复

### 13.1 用户提供的运行证据（历史：事件过滤修复前）

> 历史状态：本节记录的是事件过滤修复之前的失败运行，保留为失败证据。
> 它已被第 13.4 节用户提供的修复后全新构建与回归结果取代。

以下数字由用户贴回，不是代理运行结果，也不是本节的复现输出。

| 项目 | 实际结果 |
| --- | --- |
| Debug 构建 | 退出码 0 |
| 定向测试 `RogueliteCatalog` | 通过 |
| 定向测试 `RogueliteProgression` | 通过 |
| 定向测试 `RogueliteCombat` | 通过 |
| 定向测试 `RogueliteIntegration` | 失败，5 条断言 |
| 定向 CTest | 退出码 8，总耗时 0.80 秒 |

即定向 4 个目标中 3 个通过、1 个失败，**不是完整 58/58 验收通过**；
这一次失败运行没有 Release 结果，也没有完整回归结果。5 条失败断言全部来自
同一用例 `checkLockMomentumSurvivesPauseAndTransfers`。

### 13.2 5 条断言是同一测试过滤缺陷的级联结果

该用例在恢复暂停后的「下一发命中」捕获循环里接受了任意
`GameEventType::ProjectileHit`。模拟器对敌方弹体命中玩家、以及弹体被
障碍挡下同样会发出该事件；本夹具中敌方弹体命中玩家时
`targetKind = Player`、`targetId = playerEntityId = 1`、`damage = 0`。
循环因此在这个无关事件上提前结束，没有等到玩家的第三发命中敌人。

用户观察到的 5 条失败正是这一点的级联后果，**不是 5 个独立的战斗实现
缺陷**：

| 失败断言 | 期望 → 实际 | 级联原因 |
| --- | --- | --- |
| `nextDamage` | 130 → 0 | 捕获到的是玩家被命中的 0 伤害事件 |
| 绑定目标 `focusTarget` | 1 → 0 | 误捕获的目标是玩家（id 1），不是敌人 |
| 恢复后层数 | 3 → 2 | 玩家的第三发未命中，层数未增长到 3 |
| 转移窗口剩余 | 0 → 1.266667 | 重新命中未发生，转移窗口未被结束 |
| 普通到期计时 | 1.5 → 0 | 重新绑定未发生，普通计时未重新开始 |

### 13.3 已实现的修复（落盘时为未重新编译、未测试的历史状态）

只改 `exercises/commercial_roguelite_integration.cpp` 的
`checkLockMomentumSurvivesPauseAndTransfers()` 一处局部逻辑：

- 恢复后的捕获循环只接受
  `ProjectileHit && targetKind == GameEntityKind::Enemy`，按语义目标类型
  过滤，而不是用 `damage > 0` 或
  硬编码排除某个目标编号；120 步上限与「恰好第三发」的限制原样保留。
- 恢复后先断言回到 `GameState::Playing`，再进入捕获循环。
- 循环后显式断言第三发已发出（`shots == 3`）、`nextDamage >= 0` 且
  `nextTarget != invalidEntityId`；任一不满足即 `return`，后续伤害、绑定、
  层数与计时断言绝不使用无效或未命中的数据。原有成功路径断言一条未删、
  未放宽。
- 敌方与射手保持活动；没有通过关闭敌方子弹或改动夹具来掩盖问题。

该修复落盘时**没有重新编译、没有重新运行测试、没有启动游戏**，这是当时
的历史状态。第 12.1 节的历史通过记录属于修复前版本，不能作为该修复的
证据；取代它的是第 13.4 节用户提供的修复后全新构建与回归结果。
该批次两配置全新构建 exit 0、定向 4/4、完整回归 58/58 已由用户实测通过，
作为第一批历史验收证据保留（26 项集成测试基线）；最新的 2A 通用卡自动化验收结果见第 14 节。

---

## 13.4 第一批自动化回归与初步手玩（用户提供，第一批历史记录）

以下数字全部由用户在事件过滤修复后的一次全新构建中提供，不是代理运行
结果，也不是本节的复现输出。

| 项目 | 实际结果 |
| --- | --- |
| Debug 全新构建 | 退出码 0 |
| Debug 定向（`RogueliteCatalog`/`RogueliteProgression`/`RogueliteCombat`/`RogueliteIntegration`） | 4/4 通过，退出码 0，2.03 秒 |
| Debug 完整 CTest | 58/58 通过，退出码 0，24.08 秒 |
| Release 全新构建 | 退出码 0 |
| Release 定向（同上 4 项） | 4/4 通过，退出码 0，1.66 秒 |
| Release 完整 CTest | 58/58 通过，退出码 0，23.24 秒 |

- 完整回归由用户按本项目既有约定执行：把 `TEMP`/`TMP` 指向项目内
  `out/build/x64-Publish/Testing/RogueliteTemp`，并用 `try/finally` 还原。
  这里只描述用户提供的执行过程，未独立核实该环境状态。
- 第 12.1 节的 23.19 / 21.34 / 8.01 秒属于更早版本的历史耗时，与本批次无关。
- 第 13.1 节记录的 5 条失败与第 13.3 节的待复测状态是历史状态，已被本次
  全新构建与回归取代；该失败的真实原因仍是第 13.2 节描述的测试事件过滤
  缺陷，失败证据保留未删。

初步手玩（仅表示用户未报告明显问题）：

| 手玩场景 | 用户反馈 |
| --- | --- |
| FocusFire 基础手玩 | 「没什么大问题」 |
| ArcLink 基础手玩 | 「没什么大问题」 |

这两项是初次（initial）手玩，用户没有逐项确认第 8.4 节清单，也没有明确
确认已持有或测试 LockMomentum、ConcentratedDischarge，未确认 12 张强化卡
全部覆盖、全部地图、全部核心、平衡或单局时长。因此第 8.4 节的详细清单
仍未勾选，不能据此声称综合性的端到端玩法验收完成。

当前验收边界（第一批历史基线）：

- 已由用户实测完成：第一批两配置全新构建（exit 0）、定向 4 项（4/4）、
  完整回归（Debug 58/58、Release 58/58），以及 FocusFire 与 ArcLink
  两项初步手玩。
- 仍未完成（在该批次阶段）：12 张强化卡的真实战斗逐卡验证与测试覆盖（随后在第 14 节由 2A 完成 6 张通用卡覆盖，2B 专属卡仍待办）、第 8.4 节的完整
  逐项人工验收、全部核心的可行性与平衡评估、波次曲线与单局时长调优。
- 本文件不对 Git 提交状态作结论；本文档更新未执行构建、测试或任何
  Git 操作。

---

## 14. 2A 六张通用卡测试补全落盘与状态同步

### 14.1 已完成的文字澄清与表述修正（历史记录）

2A 批次此前落地的说明/描述文字修正：

- 速射（FireRate）的中文与英文描述字符串已改为按
  `基础间隔 ÷ (1 + 0.10 × 等级)` 表述，与既有 10%/级 的数值口径一致。
  该改动仅限 `src/core/RogueliteUpgradeCatalog.cpp` 的描述字符串，
  未改动任何调参常量、数值计算或战斗逻辑。
- 该文字修正由一个小型目录子任务完成，退出码 0，且只改动上述描述字符串。

### 14.2 历史服务失败记录（保留）

- 此前三个测试实现调用（`out/Testing/Harness/roguelite-2a-20261003-192743`
  下的 `implementation.log`、`implementation-retry.log`、`fire-rate.log`）
  曾以退出码 1 结束，失败原因均为 `DeepSeek Messages transport failed`。
  该记录作为历史服务中断证据保留。

### 14.3 六张通用卡 level 1 与 level 2 真实选中与战斗行为测试覆盖（代码已落盘）

在 `exercises/commercial_roguelite_integration.cpp` 中，已补齐并通过公开接口
驱动 Simulation 升级面板真实选择，覆盖六张通用卡一级和二级的真实战斗行为验证：

1. **DamageBoost（伤害强化）**：
   - 用例：`checkGeneralStrengtheningsTakeEffect()`
   - 验证独立倍率：`1 + 0.15 × 等级`（一级 1.15 倍，二级 1.30 倍而非 1.15² 复合加成）。
   - 实际命中伤害事件与敌人生命值扣减实时一致；只在最终结算处取整；排除非目标核心加成。
2. **FireRate（射速提升）**：
   - 用例：`checkFireRateChangesTheRealShotCount()`
   - 验证开火间隔：`基础间隔 / (1 + 0.10 × 等级)`。
   - 300 帧固定窗口内真实 `PlayerShot` 事件开火序列与离散量化参考模型严格逐帧一致，弹药消耗精确对应，无换弹或死敌干扰。
3. **AmmoSystem（弹药系统）**：
   - 用例：`checkAmmoSystemChangesTheRealMagazine()`
   - 验证容量：`基础容量 + 3 × 等级`；换弹时长：`max(0, 基础换弹时间 - 0.10 × 等级)`。
   - 验证真实开火扣弹、手动换弹事件及各帧进度、暂停期间换弹冻结、恢复后继续完成、弹尽自动换弹流程；覆盖二级 0 时长换弹下限边界单步完成。
4. **ArmorCore（装甲核心）**：
   - 用例：`checkArmorCoreHealsOnlyOnSelection()`
   - 验证最大生命：`基础最大生命 + 15 × 等级`，每次选取恢复 15 点生命且不超过新上限。
   - 一级与二级均覆盖真实受击受伤后的恢复与上限核对；验证面板预览、非法索引、重复确认、时间推进绝不额外回血；未受伤满血选取时不超出新上限。
5. **MobilityCalibration（机动校准）**：
   - 用例：`checkMobilityCalibrationMovesTheRealPlayer()`
   - 验证移速：`基础移速 × (1 + 0.08 × 等级)`（二级 1.16 倍）。
   - 一级与二级分别验证真实单步位移距离；避开边界裁剪及障碍碰撞干扰。
6. **BallisticCalibration（弹道校准）**：
   - 用例：`checkBallisticCalibrationChangesTheRealProjectile()`
   - 验证散布：`max(0, 基础散布角 - 等级)`；弹速：`基础弹速 + 60 × 等级`。
   - 受控单弹体无碰撞场景连续帧位移测速（每级正好 +1 px/frame）；散布偏角转换为角度后验证各级样本散布边界；覆盖 1 点基础散布与 1 级卡牌抵消的归零下限。

**共享辅助函数设计与安全护栏**：
- `planStrengthening` 采用有限确定性种子表（64 种子），严格筛选并锁定目标卡连续出现且无填充卡干扰的纯净路线，杜绝填充升级卡改变玩家战斗数值；
- `replayStrengtheningPlan` 严格核对候选类型（`Strengthening`）、卡牌类型（`wanted`）、升级前等级与升级后等级（`levelBefore + 1 <= maximumLevel`），并在选取帧实时捕获 `StrengtheningSelected` 事件；
- 所有等待、重播与射击循环均具备确定性步数上限；所有断言失败后的容器与对象访问前均有有效保护。

### 14.4 测试注册与用例数量核对

- **集成测试实际注册用例数**：此前检查发现 `checkAmmoSystemChangesTheRealMagazine` 与 `checkBallisticCalibrationChangesTheRealProjectile` 未注册到 `runAll()`。在确认函数实现完整、修正弹道角度转换与安全防护后，已正式注册到 `runAll()`。
  当前 `exercises/commercial_roguelite_integration.cpp` 的 `runAll()` 实际注册用例数为 **28 项**（此前为 26 项）。
- **CTest 完整测试目标数量**：本次测试代码补全不触碰 CMakeLists.txt，不新增独立可执行测试目标，完整测试目标数量预期仍为 **58 项** 不变。

### 14.5 修复前历史测试失败记录（保留：Debug 定向 24 条断言失败）

> 历史状态：本节记录的是测试问题修复前用户手动执行 Debug 定向测试的失败记录，保留为历史失败证据，未被删除或改写成从未发生。该次失败发生在最终修正前，并已通过重新构建与两配置全量回归彻底解决（见第 14.6 节）。

用户手动执行了修复前的 Debug 定向测试，实际结果如下：

| 项目 | 实际结果 |
| --- | --- |
| Debug 构建 | 退出码 0 |
| 定向测试 `RogueliteCatalog` | 通过 |
| 定向测试 `RogueliteProgression` | 通过 |
| 定向测试 `RogueliteCombat` | 通过 |
| 定向测试 `RogueliteIntegration` | 失败，共 24 条断言失败 |
| 定向 CTest | 退出码 8，总耗时 3.73 秒 |

定向测试 4 项中 3 项通过、1 项失败。24 条断言失败全部定位在集成测试内部，具体分布、根因及修复如下：

1. **机动测试一维横轴投影误判（3 条断言失败，0/1/2 级各 1 条）**：
   - 位置：`checkMobilityCalibrationMovesTheRealPlayer()`（第 1855–1864 行）。
   - 原因：原测试断言仅比较了玩家与障碍物在 X 轴上的重叠区间（`moved.player.bounds.x < obstacle.bounds.x + obstacle.bounds.w && ...`），忽略了 Y 轴维度。场景中处于完全不同垂直高度的障碍物因横轴投影覆盖玩家位移区间而被误判为发生碰撞，导致 `CHECK_FALSE` 失败。
   - 修复：包含 `core/Collision.h`，改用生产级标准二维相交测试 `neon::intersects(moved.player.bounds, obstacle.bounds)`。完整保留了“测量位置不与障碍相交”的原有断言，未改动期望值，保留 0/1/2 级实际位移距离及理论倍率核对。

2. **弹道测量场景未给散布预留垂直空间（21 条断言失败）**：
   - 位置：`checkBallisticCalibrationChangesTheRealProjectile()`（第 2388–2392 行配置块及第 2479–2489 行边界断言）。
   - 原因：测试场景高度为 16 像素（`worldBounds = Rect{ 0.0f, 650.0f, 400.0f, 16.0f }`），玩家中心位于 `y = 658.0`，默认弹体大小为 8 像素，生成时弹体底部即位于 `658.0 + 8.0 = 666.0`（恰等于场景下边界）。在测量帧内，当下发具有向下散布速度（$v_y > 0$）的弹体时，单步移动后弹体完整矩形立即超出场景下边界，触发边界检查失败。此问题并非弹速或散布逻辑错误，而是测试场景未预留垂直空间。
   - 修复：评估后仅调整测试局部配置 `config.playerProjectileSize = 2.0f;`。在 `y = 658.0` 生成时弹体底部为 660.0，距下边界 666.0 有 6px 余量、距上边界 650.0 有 8px 余量；在最高 720px/s 弹速及 3° 散布角下单步垂直位移仅约 0.63px，确保测量帧内完整矩形均位于场景内。该修复保留了原有单行敌人（`y = 650`）布局、水平瞄准基准及视线无阻，不修改生产代码弹体生成与越界规则，保留全部位移、角度、16 样本及归零测试。
   - 顺便修正：将该用例中“每级增加 fifty pixels per second”的错误注释修正为“sixty pixels per second”，与数值保持一致。

### 14.6 本轮最终实测结果（用户提供，2A 自动化验收通过）

在完成上述机动与弹道测试问题修复后，用户手动执行了完整重新构建与两配置全量回归，实际结果如下：

| 验收项 | Debug | Release |
| --- | --- | --- |
| 完整重新构建 | 退出码 0 | 退出码 0 |
| 四项肉鸽定向测试 | 4/4 通过，退出码 0，2.43 秒 | 4/4 通过，退出码 0，1.80 秒 |
| 完整回归 | 58/58 通过，退出码 0，28.75 秒 | 58/58 通过，退出码 0，24.76 秒 |

- **四项肉鸽定向测试**：涵盖 `RogueliteCatalog`、`RogueliteProgression`、`RogueliteCombat`、`RogueliteIntegration`，在 Debug 下 2.43 秒、Release 下 1.80 秒全部通过。
- **完整回归执行环境说明**：按用户执行的命令使用项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP`，并通过 `finally` 恢复。此处注明为用户提供的执行过程，不声称独立核实了环境。
- **耗时与批次区分**：
  - 本轮最终回归（28 项集成用例，58 项完整 CTest 目标）：Debug 28.75 秒，Release 24.76 秒；
  - 第一批历史回归（第 13.4 节，26 项集成用例，58 项完整 CTest 目标）：Debug 24.08 秒，Release 23.24 秒；
  - 修复前中间失败运行（第 14.5 节，Debug 定向）：3.73 秒（退出码 8）；
  - 各批次与不同配置耗时清晰区分，绝不混用。

### 14.7 验收结论与严格边界声明

**验收结论**：
> **2A 六张通用强化卡一级、二级的真实选择与行为测试，通过本轮 Debug 和 Release 自动化验收。**
> 六张通用卡（DamageBoost、FireRate、AmmoSystem、ArmorCore、MobilityCalibration、BallisticCalibration）通过真实升级面板选择、真实命中伤害/射速/弹匣与换弹/生命与回血/位移与碰撞/弹速与散布边界核验，集成测试 28 个用例在 Debug 与 Release 双配置下全部通过。

**严格排除与禁止声明（边界限定）**：
- **不得声明**完整肉鸽第二阶段已完成；
- **不得声明**所有专属卡已全面验证；
- **不得声明**整体平衡已完成；
- **不得声明**完整人工验收已完成；
- **不得声明**游戏已达到上线标准。

### 14.8 剩余待办事项与风险

1. **2B 六张专属强化卡战斗覆盖**：聚焦（DeepFocus、LockMomentum）、贯穿（DeepPenetration、PenetrationAmplifier）、电弧（ExtendedCircuit、ConcentratedDischarge）的真实战斗行为及与核心组合的深度测试尚未全面覆盖；
2. **完整人工玩法验收**：第 8.4 节人工手玩验收清单仍有大量项待全面核对与逐项确认；
3. **三核心与全部强化卡平衡评估**：12 张强化卡与 3 种核心的综合强度、选取率及战斗手感平衡评估尚未完成；
4. **波次曲线和单局时长调优**：10–15 分钟单局节奏调优未开展；
5. **操作确认**：本次操作未修改生产代码、未运行构建、测试、游戏或任何 Git 命令。

### 14.9 当前 2A 状态小结

| 项目 | 状态 |
| --- | --- |
| 速射描述文字修正 | 已完成（仅描述字符串，退出码 0） |
| 六张通用卡 level 1/2 真实选卡与战斗测试 | 代码已实现落盘并通过双配置自动化验收 |
| 缺口用例注册（AmmoSystem / BallisticCalibration） | 已补充注册至 runAll()，当前集成测试共 28 项 |
| 机动测试二维碰撞判定修复 | 已改用 neon::intersects（消解 3 条失败） |
| 弹道测试垂直空间与注释修复 | 已设 playerProjectileSize=2.0f 预留上下余量并修正注释（消解 21 条失败） |
| 集成测试用例数 | 28 项（此前 26 项） |
| 完整 CTest 目标数 | 58 项（CMake 未变动，全部通过） |
| 历史服务失败记录 | 原样保留（DeepSeek transport failed） |
| 第一批回归证据 | 原样保留（第 13.4 节，58/58 通过，Debug 24.08s / Release 23.24s） |
| 修复前 Debug 定向测试失败记录 | 原样保留（退出码 8，3.73s，3/4 通过，24 条断言失败，见第 14.5 节） |
| 2A 历史基线回归结果 | 2A 通过此前自动化验收（Debug 58/58 28.75s；Release 58/58 24.76s） |
| 2B 专属卡逐卡/整体平衡/人工全量验收/波次曲线 | 仍未完成（待办事项保留） |

---

## 15. 2B 第一小批：聚焦专属卡与组合测试（2B第一小批通过本轮Debug与Release自动化验收）

### 15.1 范围与被测对象

本小批验证聚焦核心（FocusFire）的两张专属强化卡及其两卡组合：
- **FocusFire**：聚焦射击核心（基础加成 10%/层，上限 3 层，到期 1.5 秒）。
- **DeepFocus（深度聚焦）**：专属卡，最高 1 级（提升至 15%/层，上限 3 层即 +45%）。
- **LockMomentum（锁定动能）**：专属卡，最高 1 级（击杀后保留层数给下一目标，保留窗口 1.5 秒）。

专属卡各自最高 1 级，不存在专属卡二级。不涉及贯穿、电弧专属卡、平衡调整或波次曲线。

### 15.2 测试准备与编译接口问题修正（静态代码审查发现）

在此前首次落盘后，通过对生产逻辑（`WaveDifficulty.h`、`WaveManager.h`、`RogueliteUpgradeSystem.cpp`）及测试头文件的只读代码审查，发现并修正了测试准备与编译接口问题（未运行构建、无虚构运行失败输出）：

1. **修正候选位置固定槽位假设**：
   - **问题**：原辅助函数使用 `rogueliteOptions[0]` 判断并选择专属卡。但在生产代码中，`generateStrengtheningOffers()` 会调用 `std::shuffle` 打乱展示顺序，专属保底不等于专属卡固定在第 0 槽。
   - **修法**：遍历实际选项列表（`rogueliteOptionCount`），按 `kind == RogueliteOptionKind::Strengthening`、`strengthening == target`、`currentLevel == 0` 与 `maximumLevel == 1` 动态匹配目标，获取真实下标进行选择；单卡构筑严格只取指定卡，不取多余填充卡；两卡组合支持两种顺序；每次成功选择均逐一核验 `StrengtheningSelected` 事件的卡牌类型与实际选择槽位下标（`targetId == optionIndex + 1`）；有限种子搜索（64 种子）未找到则明确报告失败断言。
2. **修正击杀场景的波次生命缩放前提**：
   - **问题**：原测试直接以 `focusConfig(100, ...)` 作为测量波次敌方生命。由于单卡在第 3 波测量、两卡组合在第 4 波测量，按 `WaveDifficulty.h` 的 `scaledEnemyHealth` 规则（第 3、4 波难度梯度均为 1），基础生命 100 会被缩放至 110，导致基础 100 伤害无法首击击杀；且若场内第二敌人生命同样过低，转移的一击会导致第二敌人立即死亡，无法验证命中存活新目标后的绑定状态。
   - **修法**：按实际测量波次设计局部基础生命，并在开火前显式断言目标实际生命满足预期击杀条件（第 N 击前累计伤害不足以击杀、第 N 击后足以击杀）；1 击击杀通过受控点射与闲置自然过期将目标预削弱至 $\le 100$ HP（且维持 0 层聚焦与干净状态）；2 击击杀使用基础 180（第 3/4 波缩放为 198 HP）；3 击击杀使用基础 280（第 3/4 波缩放为 308 HP）；并在击杀前明确断言第二存活目标具备足够生命承受转移伤害并保持存活与目标绑定。
3. **修正几何遮挡与目标选择机制**：
   - **问题**：单行共线布局（$y=650$）中，容器遍历顺序（`snap.enemies[0]` 或 `front()`）不等于射线路径顺序，若目标前方存在更近敌人会被拦截。
   - **修法**：增加局部辅助函数 `findUnblockedLivingEnemy`，根据玩家位置与射击方向精确计算无阻挡的最近存活目标；引入 `executeVerifiedShot` 辅助函数，逐发核验确实发射且命中、`hitTargetId` 等于预定目标、击杀归属该目标（`killedEntityId == targetId`）、以及目标实际生命扣减与伤害一致；前置条件失败先记录断言并安全退出，杜绝连锁假断言。
4. **补齐组合双顺序与单卡的完整行为测试**：
   - **问题**：原两卡组合（`DeepThenLock` 与 `LockThenDeep`）仅比对了面板最终参数，未对两种顺序分别执行完整的实战转移伤害验证。
   - **修法**：补齐单独 LockMomentum（1 击保留 1 层转移 110、2 击保留 2 层转移 120、3 击保留 3 层转移 130）；对 `DeepThenLock` 与 `LockThenDeep` 两种获取顺序均执行相同的受控战斗验证（1 击保留 1 层转移 115、2 击保留 2 层转移 130、3 击保留 3 层转移 145），证明战斗行为与获取顺序严格无关。
5. **静态审查编译接口与断言宏兼容性修复**：
   - **枚举类型对齐**：`findCoreOptionIndex()` 与 `findStrengtheningOptionIndex()` 将误用的 `PanelOptionKind` 修正为头文件 `core/RogueliteUpgradeTypes.h` 实际定义的 `RogueliteOptionKind::Core` 与 `RogueliteOptionKind::Strengthening`；
   - **断言宏兼容性转换**：`exercises/roguelite_test_support.h` 中未定义 `CHECK_LE` 与 `CHECK_GT`，在保持完全一致比较语义且不修改测试支持头文件的前提下，对 12 处比较断言改用已有的 `CHECK_TRUE(caseName, a <= b)` 与 `CHECK_TRUE(caseName, a > b)`，不放宽、不删除任何断言；
   - **显式包含 WaveDifficulty.h**：测试代码直接调用了 `neon::scaledEnemyHealth`，显式新增 `#include "core/WaveDifficulty.h"`，避免依赖其他头文件的间接包含；
   - **只读核对类型与宏完整性**：静态审查确认新增功能块所引用的所有事件类型、状态枚举、快照结构体字段及宏均真实存在，未猜接口，未扩大修改范围；
   - **消除重复函数定义**：删除此前添加的重复 `playerProjectileCount`，统一复用第 2244 行的原有实现（全文件唯一定义）；
   - **说明**：上述编译接口问题由静态代码审查发现，未执行实际构建，不虚构编译失败输出。

### 15.3 构筑与战斗行为实际代码覆盖清单

1. **四种构筑与目录一致性（`checkFocusFireBuildVariantsAndCatalogConsistency`）**：
   - 构筑 A（FocusFire 核心）：基础 10%/层，上限 3 层，到期 1.5s，无击杀保留；
   - 构筑 B（FocusFire + DeepFocus）：加成 15%/层，上限 3 层，无击杀保留；
   - 构筑 C（FocusFire + LockMomentum）：加成 10%/层，上限 3 层，击杀保留 1.5s；
   - 构筑 D（FocusFire + 双卡）：双获取顺序（`DeepThenLock` 与 `LockThenDeep`），加成 15%/层，上限 3 层，击杀保留 1.5s。
2. **DeepFocus 真实伤害与层数（`checkDeepFocusDamageAndStackProgression`）**：
   - 存活目标 5 发点射无并发干扰，逐发核验命中、伤害、生命扣减与层数递增；
   - 独立期望：无卡 100/110/120/130/130；持卡 100/115/130/145/145；击杀后层数与计时清零（无保留）。
3. **LockMomentum 击杀保留与组合转移（`checkLockMomentumRetentionAndComboDamage`）**：
   - 单独 LockMomentum：1 击击杀保留 1 层（转移伤害 110）；2 击击杀保留 2 层（转移伤害 120）；3 击击杀保留 3 层（转移伤害 130）；
   - 双卡组合（顺序一 `DeepThenLock`）：1 击击杀保留 1 层（转移伤害 115）；2 击击杀保留 2 层（转移伤害 130）；3 击击杀保留 3 层（转移伤害 145）；
   - 双卡组合（顺序二 `LockThenDeep`）：1 击击杀保留 1 层（转移伤害 115）；2 击击杀保留 2 层（转移伤害 130）；3 击击杀保留 3 层（转移伤害 145）；
   - 2 击击杀间隔等待 0.5 秒（普通计时余 1.0 秒），击杀后验证保留计时重置为完整 1.5 秒（绝不继承 1.0 秒）；
   - 转移命中后新目标保持存活，层数递增，重新绑定为当前聚焦目标。
4. **过期与目标切换边界（`checkFocusFireSwitchAndExpiryBoundaries`）**：
   - 左右双存活目标切换：打左侧 2 发叠 2 层，直接换打右侧存活敌人，首发为基础伤害 100（不继承旧层数），击后聚焦目标切换并更新为 1 层；
   - 普通聚焦过期：打 1 发后闲置 91 帧（1.517s），层数与目标归零；再射击恢复基础伤害 100；
   - 击杀保留过期：保留 2 层后闲置，验证 0.5s（余 1.0s）、1.4s（余 0.1s）、92 帧（1.533s 归零）；过期后射击新敌人造成基础伤害 100。
5. **暂停与波次/重置清理（`checkFocusFirePauseAndResetCleanups`）**：
   - 普通计时暂停 60 帧冻结，恢复后继续倒数；保留计时暂停 60 帧冻结，恢复后在剩余时间内成功命中第二目标转移；
   - 既有用例 `checkLockMomentumSurvivesPauseAndTransfers` 完整保留；
   - 波次内建立聚焦状态，过波至升级面板自动清空，下一波零残留；调用公开 `Simulation::reset()`，状态、核心、强化均清零。

### 15.4 修复前 Debug 定向测试失败记录（保留：退出码 8，共 2 条断言失败）

> 历史状态说明：本节记录的是最终修正前用户手动执行 Debug 定向测试的真实失败记录，保留为历史失败证据，未被删除或改写成从未发生。该次失败已在最终修正后经两配置全量回归彻底解决（见第 15.5 节实测结果）。

用户手动执行了最终修正前的 Debug 定向测试，实际结果如下：

| 项目 | 实际结果 |
| --- | --- |
| Debug 重新构建 | 退出码 0 |
| 定向测试 `RogueliteCatalog` | 通过 |
| 定向测试 `RogueliteProgression` | 通过 |
| 定向测试 `RogueliteCombat` | 通过 |
| 定向测试 `RogueliteIntegration` | 失败（退出码 8，共 2 条断言失败） |
| 定向 CTest 总耗时 | 3.91 秒 |

定向测试 4 项中 3 项通过、1 项失败。2 条断言失败定位及归因分析如下（区分已核实问题与推断）：

1. **过期测试弹体前置条件过宽（1 条断言失败，归因分析）**：
   - **位置**：`checkFocusFireSwitchAndExpiryBoundaries()`（原第 4088 行）。
   - **实测现象**：`retainedSnap.projectiles.empty()` 失败。
   - **归因分析**：已确认原断言要求所有阵营弹体为空，超过测试所需条件；敌方弹体是符合当前场景的解释，尚未采集失败帧阵营证据（当前测试输出未包含弹体阵营快照）。测试原本意图是确保“不存在残留玩家弹体刷新聚焦”，但 `projectiles.empty()` 断言全场无任何弹体，要求连非玩家弹体也不存在，超出了计时测试的必要前置条件。
   - **修复与保障**：复用已有辅助函数 `playerProjectileCount(snapshot)`（第 2244 行，全文件唯一定义），将断言明确改为 `CHECK_EQ(caseName, 0, playerProjectileCount(retainedSnap))`（第 4033 行 `hitSnap` 亦同步按阵营对齐）。保留“不存在残留玩家弹体刷新聚焦”的完整保障；未为了清空敌方弹体而额外推进时间，杜绝改变 1.5 秒保留窗口的测量起点。同时核对新增功能块中其他 `projectiles.empty()` 断言：波次结束、选择面板（`panelSnap`）、下一波初始（`wave3Snap`）及 `sim.reset()` 清理要求全部弹体为空，保留原有完整断言，未作全局替换。

2. **跨波次清理用例固定第 0 槽选卡污染（1 条断言失败，推断与实际核对归因）**：
   - **位置**：`checkFocusFirePauseAndResetCleanups()`（原第 4313 行与第 4329 行）。
   - **实测现象**：第 3 波首击目标预期伤害 100，实际为 115 导致断言失败。
   - **归因分析**：该测试在第 2 波击杀完全部敌人进入强化选择面板时，使用了盲目选择 `takeOption(sim, 0)`。虽然场景配置由 `seedDeep` 驱动，但生成强化候选时 `generateStrengtheningOffers()` 会洗牌打乱槽位顺序，专属卡并不固定在第 0 槽。若第 0 槽恰好随机为通用伤害强化卡 `DamageBoost`，玩家选卡后 `damageMultiplier` 变为 1.15，导致第 3 波全新目标的首发攻击实际产生 115 伤害，与额外伤害强化效果完全吻合。
   - **修复与保障**：在真实面板中改用 `findStrengtheningOptionIndex(panelSnap, RogueliteStrengtheningType::DeepFocus)` 动态查找 `DeepFocus`，断言下标合法、未取得（`currentLevel == 0`）且最高 1 级（`maximumLevel == 1`），再按实际下标选取。核对选择成功后显式断言：
     - 已持有 `DeepFocus`（`focusFire.enabled == true`，`focusFire.damagePerStack == 0.15f`）；
     - `damageMultiplier` 仍为 1.0（杜绝通用增伤卡污染）；
     - 聚焦状态已清零、全部弹体已清理；
     - 第 3 波全新目标首击实际伤害独立预期为 100（首击前 0 层加成），击中后建立 1 层聚焦；
     - 对 `wave3Target` 的存在性及 `executeVerifiedShot` 返回值增加严格检查，若目标不存在或射击核验失败则记录失败并安全退出，杜绝忽略返回值后继续执行后续 `reset()` 断言。

### 15.5 本轮最终实测结果（用户手动执行并提供）

以下结果由用户手动执行并提供：

| 验收项 | Debug | Release |
| --- | --- | --- |
| 完整重新构建 | 退出码 0 | 退出码 0 |
| 四项肉鸽定向测试 | 4/4 通过，退出码 0，2.62 秒 | 4/4 通过，退出码 0，1.83 秒 |
| 完整回归 | 58/58 通过，退出码 0，27.16 秒 | 58/58 通过，退出码 0，24.03 秒 |

- **四项肉鸽定向测试**：`RogueliteCatalog`、`RogueliteProgression`、`RogueliteCombat`、`RogueliteIntegration` 均 4/4 通过，退出码 0。
- **测试目标与用例数量**：集成测试当前注册 **33 项**用例（原 28 项 + 本批新增 5 项），完整 CTest 测试目标数量仍为 **58 项**。
- **环境与执行过程声明**：完整回归按用户执行的命令使用项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP`，并通过 finally 恢复。注明这是用户提供的执行过程，不声称独立核实了环境。
- **本轮验收范围限定（严格限定，不扩大结论）**：
  1. `FocusFire` 基础核心构筑；
  2. `DeepFocus` 单卡；
  3. `LockMomentum` 单卡；
  4. 两卡组合及两种获取顺序（`DeepThenLock` 与 `LockThenDeep`）；
  5. 真实战斗行为：实际伤害、叠层、击杀保留与转移、过期、暂停冻结、波次及 `Simulation::reset()` 清理测试。

### 15.6 测试用例注册与数量核对

- **新增集成测试用例（5 项）**：
  1. `checkFocusFireBuildVariantsAndCatalogConsistency`
  2. `checkDeepFocusDamageAndStackProgression`
  3. `checkLockMomentumRetentionAndComboDamage`
  4. `checkFocusFireSwitchAndExpiryBoundaries`
  5. `checkFocusFirePauseAndResetCleanups`
- **原有测试用例**：2A 阶段原 28 项集成用例全部保留，有效断言一条未动、未放宽。
- **集成测试实际注册用例数**：当前为 **33 项**（此前为 28 项）。
- **CTest 完整测试目标数量**：未触碰 `CMakeLists.txt`，未新增独立可执行测试目标，完整测试目标数量仍为 **58 项**。

### 15.7 状态与严格边界声明

- **当前状态声明**：**2B 第一小批通过本轮 Debug 与 Release 自动化验收。**
- **严禁借用或混淆历史数据**：
  - 2A 完整回归历史基线：Debug 28.75s / Release 24.76s；
  - 2B 第一小批完整回归实测：Debug 27.16s / Release 24.03s；
  两者独立记录，明确区分，不混用耗时。
- **保留全部历史证据**：
  - 2A 全部实测数字与全部历史失败记录（2A 中间 24 条断言失败、服务传输失败等）；
  - 本批静态审查发现的候选槽位假设、生命缩放、目标遮挡、错误枚举、未定义宏和重复函数问题；
  - 本批修正前 Debug 定向 3/4 通过、2 条断言失败、总耗时 3.91s、退出码 8 的真实记录；
  - 敌方弹体归因保留证据边界（未采集失败帧阵营证据，不因最终测试通过倒推确认）。
- **保留未完成事项（严禁扩大结论）**：
  1. 2B 第二小批：贯穿专属卡（`DeepPenetration`、`PenetrationAmplifier`）；
  2. 2B 第三小批：电弧专属卡（`ExtendedCircuit`、`ConcentratedDischarge`）；
  3. 完整人工玩法验收（第 8.4 节清单）；
  4. 三核心与全部 12 张强化卡的综合平衡评估；
  5. 10–15 分钟单局波次曲线调优。
  - **声明**：不得声明完整 2B、完整肉鸽第二阶段、整体平衡、人工验收或上线准备全部完成。

### 15.8 当前 2B 第一小批状态小结

| 项目 | 状态 |
| --- | --- |
| 候选位置假设修复 | 遍历 real options 动态按属性查找下标，严格核验 StrengtheningSelected 事件下标与卡牌 |
| 波次缩放生命前提修复 | 按 WaveDifficulty 测量波次配置局部基础生命，开火前断言目标实际生命与击杀阈值，确保转移目标存活绑定 |
| 目标选择与射线阻挡修复 | 增加 findUnblockedLivingEnemy 几何最近无遮挡选择与 executeVerifiedShot 严格逐发核验 |
| 双获取顺序与单卡覆盖 | LockMomentum 单卡（110/120/130）与组合双顺序 DeepThenLock / LockThenDeep（115/130/145）均完成全量实战转移测试 |
| 存活切换 / 普通过期 / 保留过期边界 | 代码已实现落盘并包含无阻挡验证 |
| 暂停冻结 / 波次清理 / reset() 清理 | 代码已实现落盘 |
| 静态审查编译接口与断言宏修正 | RogueliteOptionKind 对齐、12 处 CHECK_TRUE 替代未定义宏、显式包含 WaveDifficulty.h，消除重复函数定义，无虚构构建报错 |
| 历史暂停转移用例（checkLockMomentumSurvivesPauseAndTransfers） | 原样保留未改动 |
| 修正前 Debug 定向测试失败记录 | 原样保留（退出码 8，3.91s，3/4 通过，2 条断言失败，见第 15.4 节） |
| 弹体前置条件过宽修复 | 复用已有 playerProjectileCount == 0，保留玩家弹体清理保障，不额外推帧，保留波次/面板/reset 完整断言 |
| 跨波次第 0 槽选卡污染修复 | 改为真实面板动态查找 DeepFocus，断言 damageMultiplier==1.0，首击预期 100 伤害，增加严格返回检查与退出防护 |
| 集成测试用例数 | **33 项**（此前 28 项） |
| 完整 CTest 目标数预期 | **58 项**（CMake 未变动） |
| 2A 历史基线与实测数据 | 原样保留（Debug 28.75s / Release 24.76s） |
| 2B 第一小批实测结果 | 58/58 通过（Debug 27.16s / Release 24.03s，定向 Debug 2.62s / Release 1.83s） |
| 当前 2B 第一小批代码运行状态 | **2B 第一小批通过本轮 Debug 与 Release 自动化验收**（范围严格限定于聚焦专属卡及组合） |
| 贯穿/电弧专属卡/整体平衡/人工全量验收/波次曲线 | 仍未完成（待办事项保留） |

---

## 16. 2B 第二小批：贯穿专属卡与组合真实战斗验证

### 16.1 本批范围与专属卡设定

- **核心卡**：`PiercingRounds`（贯穿核心）
- **专属强化卡**：
  - `DeepPenetration`（深度穿透）：最高 1 级，额外目标上限由 1 提升至 2（最多命中 3 目标）。
  - `PenetrationAmplifier`（穿透增幅）：最高 1 级，穿透衰减倍率由 0.60 提升至 0.85。
- **排除范围**：不涉及电弧专属卡、平衡调整或波次曲线；保持两张专属卡最高 1 级，无专属卡 2 级。

### 16.2 五个独立构筑场景要求与期望数值

所有场景均由真实 `Simulation` 驱动，不修改生产逻辑与数值：

1. **Build A：仅核心 PiercingRounds（无专属卡）**
   - `maximumExtraTargets = 1`（最多命中 2 目标）
   - 首个目标倍率 1.10f（基准 100 伤害时为 110），后续目标倍率 0.60f（基准 100 伤害时为 60）
2. **Build B：PiercingRounds + DeepPenetration（无 PenetrationAmplifier）**
   - `maximumExtraTargets = 2`（最多命中 3 目标）
   - 首目标 1.10f（110），后续目标 0.60f（60, 60）
3. **Build C：PiercingRounds + PenetrationAmplifier（无 DeepPenetration）**
   - `maximumExtraTargets = 1`（最多命中 2 目标）
   - 首目标 1.10f（110），后续目标 0.85f（85）
4. **Build D1：PiercingRounds + DeepPenetration -> PenetrationAmplifier**
   - `maximumExtraTargets = 2`（最多命中 3 目标）
   - 首目标 1.10f（110），后续目标 0.85f（85, 85）
5. **Build D2：PiercingRounds + PenetrationAmplifier -> DeepPenetration**
   - `maximumExtraTargets = 2`（最多命中 3 目标）
   - 首目标 1.10f（110），后续目标 0.85f（85, 85）
   - 验证两卡取得顺序无关，终态构筑数值严格一致。

### 16.3 覆盖的七项真实战斗边缘边界与断言机制

1. **跨 tick 多目标命中**：单发穿透弹跨多个 tick 依次命中不同目标，断言目标间距大于单帧位移（`spacing > speed * fixedStep`），确保各命中发生在其真实接触 tick（$T_3 > T_2 > T_1$），严格保持弹体生命周期与打击预算递减（非单帧瞬时全中），超出预算的后续目标不受伤害。
2. **同 tick 扫掠判定顺序**：超高速弹体在同一物理步（tick）内掠过多个目标时，严格按照沿弹道扫掠路径的接触距离/接触时间先后顺序（`sweptPointContact` 排序）依次结算。通过种子搜索机制断言容器内敌人存储顺序与几何位置顺序不同，证明并非碰巧按容器遍历顺序结算；超出穿透上限的后续目标不受伤害。
3. **跨帧持续重叠防重算（`hasHit` 语义）**：低速弹体（配置 15.0s 充足寿命与 240px 场景确保物理可达）在多个连续帧内停留在同一目标碰撞体内时，统计并断言连续停留帧数 $\ge 2$ 帧。同一目标只能受到一次伤害（110）并消耗一次穿透预算，后续重叠帧不得重复扣血或重复触发击中事件；随后弹体穿出继续命中下一目标（60 伤害）。
4. **击杀穿透与结算唯一性**：击中前序目标造成致命伤害并完成击杀后，弹体继续穿透击中后续目标。断言两个死亡目标均各自产生恰好 1 次 `EntityDied` 和 1 次 `PresentationEventType::EnemyDied`，得分严格增加 200，并保留第 3 个存活且完全未受伤害的目标证明预算终止；击杀判定计入波次血量缩放（`scaledEnemyHealth`）。
5. **障碍物阻挡阻断机制**：穿透弹不可穿透障碍物。通过 `segmentIntersectsRect` 验证 2D 射线与障碍物及前后敌人的共线接触次序，消除偏轴假阻挡；基于弹道位置及无实体 ID 的 `ProjectileHit` 判定障碍物碰撞，不依赖虚构的 `targetKind == Obstacle` 契约：
   - **Scenario 5b（障碍物位于目标之间）**：前面的目标受到对应伤害，弹体撞障销毁，障碍物后面的目标不受伤害；
   - **Scenario 5a（障碍物位于首个目标之前）**：弹体在撞障后销毁，所有目标不受伤害。
6. **终值取整验证**：覆盖基准伤害 11，验证最终伤害取整规则（`roundFinalDamage`：`std::max(1, static_cast<int>(std::round(raw)))`），并通过 `findEnemy` 查验实际实体扣血：
   - 首个目标：`round(11 * 1.10) = 12`；
   - 未增幅额外目标：`round(11 * 0.60) = 7`；
   - 穿透增幅额外目标：`round(11 * 0.85) = 9`。
7. **飞行中首击后暂停与清理验证**：单发弹体发射后逐帧步进至首目标命中（伤害 110），验证首目标受损、次目标完好、弹体仍在在轨飞行中；执行暂停（`command.pausePressed`），核验暂停期间弹体位置和目标生命值冻结；解除暂停后继续飞行并正确命中次目标（伤害 60）。在调用 `Simulation::reset()` 之前，先建立真实在轨飞行的玩家穿透弹，再执行 reset，验证波次边界与 `reset()` 彻底清理所有残留弹体与穿透状态。

### 16.4 本批新增测试函数清单

在 `exercises/commercial_roguelite_integration.cpp` 中新增 5 个真实集成测试用例：

1. `checkPiercingRoundsBuildVariantsAndCatalogConsistency`：验证卡牌图鉴元数据一致性、Build A/B/C/D1/D2 的五种构筑状态、选择事件与双顺序终态一致性。
2. `checkPiercingRoundsMultiTargetAndSweepOrder`：验证单发弹体跨 tick 递进命中与打击预算递减（Build A 命中 2、Build B 命中 3、Build C 命中 2、Build D1 命中 3、Build D2 命中 3，各构筑超出预算的目标严格存活且未受伤害），以及超高速单 tick 扫掠按接触距离顺序结算（结合容器顺序相异断言）。
3. `checkPiercingRoundsOverlapAndKillPenetration`：验证慢速弹体多帧重叠防重扣血与防重触发（断言重叠连续停留 $\ge 2$ 帧，`hasHit` 语义），以及双目标致命击杀（计入 `scaledEnemyHealth`）后弹体继续穿透与双目标各自单次死亡/得分/表现结算，保留存活第 3 目标。
4. `checkPiercingRoundsObstacleBlockingAndRounding`：验证地图障碍物阻挡阻断机制（目标间阻断 Scenario 5b 与首目标前阻断 Scenario 5a，均由 `segmentIntersectsRect` 校验 2D 几何共线次序，选卡与准备失败严格退出），以及基准伤害 11 时的终值取整（12、7、9）与实体扣血。
5. `checkPiercingRoundsPauseAndResetCleanups`：验证单发弹体首击后暂停冻结位置与碰撞、解除暂停恢复次击命中，以及建立在轨弹体后再执行 `Simulation::reset()` 彻底清理弹体与穿透构筑。

### 16.5 静态审查发现的六项缺口与补齐改进记录

在本批测试代码编写与落盘过程中，经静态审查识别出 6 项严密性缺口，已全部实施最小修改补齐：

1. **反向组合（`AmpThenDeep`，Build D2）实战战斗验证补齐**
   - **审查缺口**：此前 Build D2 仅与 Build D1 比较了构筑参数一致性，多目标实战只覆盖了 `DeepThenAmp`。
   - **补齐方案**：Build D2 同样通过真实动态选卡（先取 `PenetrationAmplifier` 再取 `DeepPenetration`），在单发射击观测中严格验证：同一发玩家弹体（相同 `sourceId`）按几何位置顺序依次命中 Target 0、1、2，伤害严格为 110、85、85；命中后通过 `findEnemy` 精确核验扣血；显式断言第 4 个目标（Target 3）存在且完全未受伤害（比较射击前后实际生命：`t3->health == targets[3].health`，因敌人快照无 `maxHealth` 字段），证明打击预算严格终止。
2. **单发弹体完整生命周期观测器（`PiercingShotObservation` / `firePiercingShotAndObserve`）强化与伤害事件关联**
   - **审查缺口**：此前观测器直接收集所有 `sourceKind == Projectile` 的命中事件，混入了敌方弹体；普通伤害事件（`DamageApplied`）本身不携带弹体来源编号，若直接用 `ev.sourceId` 过滤会导致无法关联；未区分步数耗尽与弹体正常销毁；后续生命扣减仅遍历容器存在模糊匹配风险。
   - **补齐方案**：
     - 开火前前置断言 `playerProjectileCount == 0`，确保场上无残留玩家弹体；
     - 严格断言本次仅开火 1 次（`shotsFired == 1`）；
     - 从首次有效命中锁定该发玩家弹体的 `sourceId`，后续命中严格匹配同一 `sourceId`，过滤敌方弹体；
     - 普通伤害事件（`DamageApplied`）先于命中事件发射且无弹体来源 ID，测试在同一步内将其与已确认属于该弹体的 `ProjectileHit` 按目标编号和伤害值进行 1:1 匹配关联，验证每个命中目标恰好产生一次对应伤害，杜绝通过不存在的 `ev.sourceId` 过滤或无条件接收所有伤害；
     - 观测器返回 `completed` 与 `budgetExhausted` 状态，若达到调用传入的最大步数预算（`maxFlightSteps`）弹体仍未销毁则显式报错失败（预算由调用参数决定，非统一 600 步）；
     - 观测结束后的扣血验证，必须先通过 `findEnemy(snapshot, targetId)` 查找到敌人指针并断言非空，再核对实际生命扣减，杜绝隐式缺失或模糊匹配。
3. **低速弹多帧持续重叠防重算的存活与接触证据**
   - **审查缺口**：原慢速配置为速度 60.0f、默认寿命 5.0f；且此前只断言了 `hitCount == 2`，未提供弹体在目标碰撞体内连续停留的证据。
   - **补齐方案**：
     - 配置充足存活期（`playerProjectileLifetime = 15.0f`）与 240px 活动范围，确保稳定覆盖两目标间距并物理可达，消除飞行距离不足的假阴性；
     - 在逐帧步进循环中，实时检测弹体位置是否位于首个目标包围盒内（`overlapWithFirst`），统计并断言连续停留帧数 `overlapFrames >= 2`；
     - 验证在连续重叠停留期间，首个目标仅被击中 1 次并扣血 110，穿透预算仅消耗 1 次，随后弹体穿出并在后续帧击中 Target 1（造成 60 伤害），且两次命中属于同一弹体 ID。
4. **障碍物二维几何射线校验与准备失败显式归因**
   - **审查缺口**：此前测试目标与障碍物可能不在同一直线上产生偏轴假阻挡；若选卡或准备场景失败未显式报错。
   - **补齐方案**：
     - 选卡（`tookCore = takeOption(...)`）与准备场景失败时，显式使用 `CHECK_TRUE` 报错并安全退出；
     - 引入真实二维线段矩形相交判定（`segmentIntersectsRect`），验证从玩家中心到终点的弹道射线上，严格穿过障碍物和目标，并断言几何接触次序（Scenario 5b: 前敌人 -> 障碍物 -> 后敌人；Scenario 5a: 障碍物 -> 后续所有目标）；
     - 障碍物命中判定基于弹道终点落在障碍物范围内、或产生无实体 ID 的 `ProjectileHit`（`targetId == invalidEntityId && value == 0`），基于实际事件字段规范判定，不依赖虚构的 `targetKind == Obstacle`（前版未依赖该虚构字段）。
5. **飞行中首击后暂停与 reset 前在轨弹体建立**
   - **审查缺口**：此前暂停测试未严格定位在“击中首目标后、击中第二目标前”的飞行间隙；reset 测试未先建立在轨飞行弹体。
   - **补齐方案**：
     - 逐帧推进并观测，直至首目标被击中（伤害 110），此时严格断言首目标已扣血、第二目标未被击中（生命未变）、弹体仍在在轨飞行中；
     - 立即执行暂停（`command.pausePressed = true`），核验暂停期间推进帧数时弹体位置冻结、敌人血量完全冻结；
     - 解除暂停后继续飞行，核验弹体命中第二目标（造成 60 伤害）；
     - 在验证 `Simulation::reset()` 清理前，先行发射一发正在飞行的玩家穿透弹，确认场上存在在轨弹体（`playerProjectileCount > 0`），然后再调用 `sim.reset()`，断言弹体被彻底清理、穿透状态完全重置。
6. **判定顺序与双重击杀结算证据补齐**
   - **审查缺口**：同 tick 扫掠用例可能碰巧与容器顺序相同；跨 tick 用例未证明发生在不同 tick；击杀穿透用例未验证两个阵亡目标的单独结算证据及存活第 3 目标。
   - **补齐方案**：
     - 同 tick 扫掠：通过种子搜索函数 `findPiercingSweepSeed`，断言快照中存活敌人的容器排列顺序与沿弹道的几何 x 轴顺序不一致（`orderDiffers == true`），证明扫掠接触排序算法确实生效；搜索失败返回明确失败标记 `0u`，并在调用处断言非零并安全退出，不返回 loopSeed 冒充成功；
     - 跨 tick 命中：使用当前配置的实际弹速（默认 600.0f）及固定步长，断言目标间距大于单步位移（`minSeparation = actualProjectileSpeed * fixedStep`），消除硬编码 500.0f 的不准确假设，确保单物理步无法跨越，命中必发生在递增的接触 tick；
     - 击杀穿透：断言两个死亡目标均各自产生恰好 1 次 `EntityDied` 和 1 次 `PresentationEventType::EnemyDied` 事件，得分增加 200，并保留第 3 个存活且未受任何伤害的目标证明穿透打击预算严格终止。

### 16.6 本轮最终实测结果（用户手动执行并提供）

以下结果由用户手动执行并提供：

| 验收项 | Debug | Release |
| --- | --- | --- |
| 完整重新构建 | 退出码 0 | 退出码 0 |
| 四项肉鸽定向测试 | 4/4 通过，退出码 0，4.97 秒 | 4/4 通过，退出码 0，1.89 秒 |
| 完整回归 | 58/58 通过，退出码 0，28.66 秒 | 58/58 通过，退出码 0，23.32 秒 |

- **四项肉鸽定向测试**：`RogueliteCatalog`、`RogueliteProgression`、`RogueliteCombat`、`RogueliteIntegration` 均 4/4 通过，退出码 0。
- **环境与执行过程声明**：以上数据均来自用户手动执行并提供，不是本代理运行所得。用户按提供的完整回归命令，在项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP`，并通过 finally 恢复。注明这是用户采用的命令方案，不声称代理独立核实了环境或恢复后的实际值。
- **本轮验收范围限定（严格限定当前已注册测试实际覆盖，不扩大结论）**：
  1. `PiercingRounds` 基础核心构筑；
  2. `DeepPenetration` 单卡；
  3. `PenetrationAmplifier` 单卡；
  4. 两卡组合及两种获取顺序（`DeepThenAmp` 与 `AmpThenDeep`）；
  5. 真实战斗行为：单发多目标命中、跨步递进与同步扫掠接触排序、持续重叠防重算（`hasHit` 语义）；
  6. 击杀后继续贯穿、死亡与得分结算唯一性（计入 `scaledEnemyHealth`）；
  7. 障碍物阻挡阻断（目标间 Scenario 5b 与首目标前 Scenario 5a）、最终伤害取整（基准 11 取整为 12、7、9）；
  8. 首次命中后飞行中暂停与恢复、波次边界及 `Simulation::reset()` 清理测试。
  - **声明**：不要将“通过当前测试”表述为证明所有可能场景均正确，也不要仅凭通过结果扩大已有覆盖描述。

### 16.7 测试用例注册与数量核对

- **新增集成测试用例（5 项）**：
  1. `checkPiercingRoundsBuildVariantsAndCatalogConsistency`
  2. `checkPiercingRoundsMultiTargetAndSweepOrder`
  3. `checkPiercingRoundsOverlapAndKillPenetration`
  4. `checkPiercingRoundsObstacleBlockingAndRounding`
  5. `checkPiercingRoundsPauseAndResetCleanups`
- **原有测试用例**：2A 原有 28 项集成用例与 2B 第一小批 5 项用例全部保留，有效断言一条未动、未放宽。
- **集成测试实际注册用例数**：当前为 **38 项**（此前为 33 项）。
- **CTest 完整测试目标数量**：未触碰 `CMakeLists.txt`，未新增独立可执行测试目标，完整测试目标数量保持为 **58 项**，不混淆两者。

### 16.8 状态与严格边界声明

- **当前状态声明**：**2B 第二小批（贯穿专属卡与组合真实战斗测试）通过本轮 Debug 与 Release 自动化验收。**
- **严禁借用或混淆历史数据（独立记录、明确区分、不混用耗时）**：
  - 2A 完整回归历史基线：Debug 28.75 秒 / Release 24.76 秒；
  - 2B 第一小批完整回归实测：Debug 27.16 秒 / Release 24.03 秒；
  - 本轮 2B 第二小批完整回归实测：Debug 28.66 秒 / Release 23.32 秒。
- **保留全部历史证据**：
  - 2A 全部实测数字与全部历史失败记录；
  - 2B 第一小批静态审查与定向测试修正历史及实测记录；
  - 2B 第二小批静态审查识别的 6 项缺口与 3 项最小修正过程（搜种返回 0u、伤害事件关联、实际弹速间距检查等）全部完整保留；
  - 不虚构本轮运行失败记录。
- **保留未完成事项（严禁扩大结论）**：
  1. 2B 第三小批：电弧专属卡（`ExtendedCircuit`、`ConcentratedDischarge`）及组合的深度战斗测试；
  2. 完整人工玩法验收（第 8.4 节清单）；
  3. 三核心与全部 12 张强化卡的综合平衡评估；
  4. 10–15 分钟单局波次曲线调优。
  - **声明**：不得声明完整 2B、肉鸽第二阶段整体、整体平衡或上线准备已经完成。

### 16.9 当前 2B 第二小批状态小结

| 项目 | 状态 |
| --- | --- |
| Build A/B/C/D1/D2 构筑与图鉴一致性 | 自动化验收通过（包含选卡事件校验与 Build D1/D2 双顺序终态一致性） |
| 反向组合 Build D2（AmpThenDeep）实战验证 | 自动化验收通过（真实选卡后同一弹体命中 110/85/85，`findEnemy` 核验扣血，第 4 目标存活未受伤害） |
| 单发弹体生命周期观测器 | 自动化验收通过（开火前 `playerProjectileCount == 0`，单发开火，玩家弹体 ID 锁定，伤害事件 1:1 关联，步数耗尽报错） |
| 跨 tick 多目标命中 | 自动化验收通过（间距基于实际弹速计算大于单帧位移，递增 tick 接触，预算递减，后续目标未受伤害存活） |
| 同 tick 超高速扫掠排序 | 自动化验收通过（`findPiercingSweepSeed` 搜种非零安全断言，容器顺序与几何顺序相异，按接触距离排序结算，预算递减） |
| 低速弹连续重叠防重算 | 自动化验收通过（15.0s 寿命/240px 范围保证可达，断言重叠连续停留 $\ge 2$ 帧，首击 110 次击 60 属于同一弹体 ID） |
| 击杀穿透与双重结算 | 自动化验收通过（`scaledEnemyHealth` 缩放，两死亡目标各自 1 次 EntityDied / 1 次 EnemyDied，得分 +200，保留存活第 3 目标） |
| 障碍物阻断与几何校验 | 自动化验收通过（`segmentIntersectsRect` 校验 2D 共线次序，选卡/准备失败显式退出，Scenario 5b/5a 阻断后方目标，无虚构字段契约） |
| 基准伤害 11 终值取整 | 自动化验收通过（12、7、9 取整规则与 `findEnemy` 实体扣血校验） |
| 飞行中首击后暂停冻结与恢复 | 自动化验收通过（首击 110 后暂停，断言次目标生命未变及位置冻结，解暂停后次击 60 命中） |
| 在轨弹体建立与 reset() 清理 | 自动化验收通过（先建立在轨弹体再调用 reset，验证弹体与穿透状态彻底清除） |
| 集成测试注册用例数 | **38 项**（2A 基线 28 项 + 聚焦 5 项 + 贯穿 5 项） |
| 完整 CTest 目标数 | **58 项**（CMake 未修改） |
| 2A 历史基线回归耗时 | Debug 28.75s / Release 24.76s（原样保留区分） |
| 2B 第一小批回归耗时 | Debug 27.16s / Release 24.03s（原样保留区分） |
| 本轮 2B 第二小批实测结果 | 58/58 通过（Debug 28.66s / Release 23.32s，定向 Debug 4.97s / Release 1.89s） |
| 当前 2B 第二小批代码运行状态 | **2B 第二小批通过本轮 Debug 与 Release 自动化验收**（范围严格限定于贯穿专属卡及组合） |
| 电弧专属卡 / 整体平衡 / 人工全量验收 / 波次曲线 | 仍未完成（待办事项保留） |

---

## 17. 2B 第三小批：电弧专属卡与组合真实战斗测试

### 17.1 覆盖范围与设计原则

本批测试覆盖电弧核心（`ArcLink`）的两张专属强化卡及其全部 5 种构筑变体，接入真实战斗、真实面板与动态种子搜索：
- **卡牌与核心定义**：
  - `ArcLink`（电弧核心）：3 击触发一次放电，主目标额外获得 0.40 倍基准伤害追加；连锁至多 2 个 150px 内的次要目标，各造成 0.40 倍基准伤害；仅直接命中积累充能（1～3），连锁次要命中不反哺充能；
  - `ExtendedCircuit`（延伸回路，Exclusive，maxLevel=1）：电弧连锁次要目标上限提升到 3 个；
  - `ConcentratedDischarge`（集中放电，Exclusive，maxLevel=1）：电弧主目标追加倍率提升到 0.80 倍。
- **5 种构筑变体**：
  - **Build A (`CoreOnly`)**：仅电弧核心，未选择专属卡；
  - **Build B (`ExtendedCircuitOnly`)**：电弧核心 + 延伸回路（不选集中放电）；
  - **Build C (`ConcentratedDischargeOnly`)**：电弧核心 + 集中放电（不选延伸回路）；
  - **Build D1 (`ExtendedThenConcentrated`)**：第 2 波后选择延伸回路，第 3 波后选择集中放电；
  - **Build D2 (`ConcentratedThenExtended`)**：第 2 波后选择集中放电，第 3 波后选择延伸回路。
- **真实闭环与严密性设计原则**：
  - **严禁直接修改配置冒充选卡**：全部变体均通过 `prepareArcCombat` 驱动真实 `Simulation` 步进至第 1、2、3 波面板并选择；
  - **动态种子与选项定位**：`findArcSeed` 动态搜索可提供目标专属卡的合法种子，`findCoreOptionIndex` 与 `findStrengtheningOptionIndex` 动态遍历选项属性，杜绝固定槽位假设；
  - **选卡事件与类型逐次断言**：逐次核验 `CoreSelected`（value = ArcLink）与 `StrengtheningSelected`（value = ExtendedCircuit / ConcentratedDischarge）及其目标槽位；
  - **单发弹体观测器 `fireArcShotAndObserve`**：开火前前置断言 `playerProjectileCount == 0`，锁定当前单发玩家弹体来源 ID，并将普通伤害事件（先于命中产生且无实体来源 ID）同物理步与 `ProjectileHit` 按目标与伤害值 1:1 匹配关联；
  - **放电与伤害分离断言**：`ArcDamaged` 为直接伤害事件，`ArcDischarged` 为次要连锁轨迹的专用 PresentationEvent（次数等于实际连锁次要目标数，不含主目标加成）；
  - **实体存活与扣血校验**：全部敌人扣血验证先通过 `findEnemy` 取得有效指针，再核实实际剩余生命；
  - **双顺序组合全覆盖**：Build D1 与 D2 均在真实选卡后执行独立实战开火与扣血验证，杜绝仅核对参数一致性而省略反向实战。

### 17.2 新增 5 项集成测试用例说明

1. `checkArcLinkBuildVariantsAndCatalogConsistency`：
   - 验证图鉴定义（`rogueliteStrengtheningDefinitionFor` 与 `rogueliteCoreDefinitionFor`）中 `ExtendedCircuit` 与 `ConcentratedDischarge` 的中英文名称、分类、exclusive 标志、归属核心与最高等级（1 级）；
   - 驱动真实升级选择验证全部 5 种构筑（Build A、B、C、D1、D2）的选卡事件序列；
   - 逐项核验快照中 `RogueliteStats::arcLink` 的 6 个关键参数（enabled、primaryTargetMultiplier、maximumChainTargets、chainMultiplier、chainRadiusPixels、hitsPerDischarge）；
   - 严格断言 Build D1 与 D2 的构筑参数完全等价。
2. `checkArcLinkChargeCyclesAndSwitchTarget`：
   - 验证充能循环：初始为 0（容量 3），第 1 击变为 1（无放电与特效），第 2 击变为 2（无放电与特效），第 3 击触发放电（造成主目标加成与次要连锁，发射 `ArcDischarged` 特效），充能严格重置为 0；
   - 真实 2D 切换场景：构建具有垂直纵深的 2D 竞技场（y 600..680，玩家位于 y=640），利用 `findUnblockedArcTarget` 动态射线与碰撞箱求交算法排查阻挡；
   - 验证第二轮循环与跨目标切换（第 4～6 击）：第 4 击命中目标 A（充能递增为 1），第 5 击无阻挡命中不同目标 B（充能递增为 2，证明切换目标不丢失充能），第 6 击无阻挡命中目标 C（触发放电并清零）；
   - 验证受控空枪：向空旷区域（y=300）射击，等待弹体飞行消亡，核验 0 命中、0 伤害且充能保持为 0。
3. `checkArcLinkExclusiveCardsAndChainedGeometry`：
   - 逐发开火核验：引入 `ThreeShotsResult` 与 `fireThreeShotsAndVerify` 辅助结构（已清理冗余参数），逐发观测 Shot 1、2、3，断言 Shot 1~2 充能递增无放电、Shot 3 触发放电与预期事件；
   - 动态候选集判定：全部 5 种构筑（A/B/C/D1/D2）实战均基于 150px 欧氏距离与 ID 排序动态计算预期次要目标，严格按 `maximumChainTargets` 截断：
     - Build A：主目标 3 次直击 (100*3) + 放电主加成 (40) = 340；次目标 1 与 2 各扣 40；第 4 目标完全未受伤害（满血存活），放电特效恰好 2 次；
     - Build B：主目标 340；次目标 1、2、3 各扣 40；第 5 目标完全未受伤害（截断证明），放电特效恰好 3 次；
     - Build C：主目标 300 + 80 = 380；次目标 1 与 2 各扣 40；后续目标未受伤害，放电特效恰好 2 次；
     - Build D1：主目标 380；次目标 1、2、3 各扣 40；后续目标未受伤害，放电特效恰好 3 次；
     - Build D2：实战执行 3 击验证，主目标扣 380，次目标 1..3 各扣 40，后续目标未受伤害，放电特效恰好 3 次；
   - 几何距离超出 150px 排除：宽场地（400px）中显式断言 `farEnemy != nullptr`，且其受到 0 伤害，生命完全不变；
   - 障碍物视线遮挡责任说明：电弧连锁在主次目标间的视线遮挡（LOS）底层规则由 `exercises/commercial_roguelite_combat.cpp` 中的 `checkArcRespectsObstacles`（注册于其 `runAll()`）覆盖，验证一个遮挡目标被排除、另一个无遮挡目标可命中；明确本批尚未提供通过 `Simulation` 的电弧障碍装配集成证据，将电弧障碍装配集成验证保留为待办事项，不因底层用例存在而宣布集成覆盖完成。
4. `checkArcLinkKillsAndUniqueSettlement`：
   - 放电主目标加成斩杀（320 hp）：前两击直击扣 200，第三击直击扣 100（余 20 hp 存活），放电 40 伤害斩杀主目标；断言主目标单次阵亡结算（恰好 1 次 EntityDied、1 次 EnemyDied、得分 +100），次要敌人扣 40 存活；
   - 直击斩杀主目标依然连锁放电（250 hp）：第三击直击直接斩杀主目标，已死亡主目标不再接收重复 ArcDamaged 伤害事件，放电依然以保存的主目标中心为源头连锁到次存活目标，次目标扣 40 存活；
   - 波次 4 多目标独立斩杀（6 个 30 hp 敌人，考虑波次缩放后生命为 33）：通过公开接口动态定位并选取 ArcLink 核心、ConcentratedDischarge 专属卡以及中立强化卡（AmmoSystem/ArmorCore/MobilityCalibration/BallisticCalibration/FireRate），严格核验选择事件与构建参数（damageMultiplier=1.0, maximumChainTargets=2, chainMultiplier=0.40），杜绝盲选填充卡；Shot 1 直击斩杀 Enemy 0（充能 1），Shot 2 直击斩杀 Enemy 1（充能 2），Shot 3 直击斩杀 Enemy 2，放电连锁斩杀 Enemy 3 和 4（各扣 40），Enemy 5 超出上限（2）未受伤害且存活（生命保持 33），总得分 +500，3 个阵亡 ID 与 PresentationEventType::EnemyDied 表现事件严格 1:1 匹配；准备与选择失败均显式报错并安全退出，无静默跳过。
5. `checkArcLinkRoundingPauseAndResetCleanups`：
   - 基础伤害 11 终值取整验证：
     - Build A：直击 11，放电主加成 round(11 * 0.40) = 4，次连锁 round(11 * 0.40) = 4，逐事件核验直击与电弧伤害数值，主目标 3 击总扣 37，次目标扣 4；
     - Build C：直击 11，放电主加成 round(11 * 0.80) = 9，次连锁 4，逐事件核验直击与电弧伤害数值，主目标 3 击总扣 42，次目标扣 4；
   - 暂停冻结验证：第 1 击后充能为 1，绑定具名局部变量避免临时 rvalue 悬空指针，暂停 30 帧，充能与敌人血量严格冻结无事件；解暂停后第 2、3 击继续正常充能并放电；
   - 波次边界清理：在波次 2 建立受控收尾场景（基准生命 50，Shot 1 击杀 Enemy 0 充能 1，Shot 2 击杀 Enemy 1 充能 2，Shot 3 击杀 Enemy 2 且放电扣 Enemy 3 40点血后充能自然归零、Enemy 3 剩余 10 点血存活；Shot 4 击杀 Enemy 3 造成充能由 0 变为 1 并在同帧触发波次结束），证明最后一次命中若无波次清理本应留下非零充能；断言进入面板时充能被清零且 projectiles 为空，杜绝使用自然归零冒充清理证据；
   - 在轨飞行弹体建立与 `Simulation::reset()` 清理：选卡进入第 3 波后建立充能 1，朝远离敌人的空旷区域（y=300）射击并通过有界等待循环捕获真实 PlayerShot 之后立即释放开火键；在 reset 前同一快照中明确核验非零充能（charge == 1）、玩家在轨弹体（playerProjectileCount > 0）与核心构筑；执行 `sim.reset()`，断言弹体清除、充能清零、核心与强化状态完全重置；捕获失败显式报错退出。

### 17.3 测试用例注册与数量核对

- **新增集成测试用例（5 项）**：
  1. `checkArcLinkBuildVariantsAndCatalogConsistency`
  2. `checkArcLinkChargeCyclesAndSwitchTarget`
  3. `checkArcLinkExclusiveCardsAndChainedGeometry`
  4. `checkArcLinkKillsAndUniqueSettlement`
  5. `checkArcLinkRoundingPauseAndResetCleanups`
- **原有测试用例**：2A 原有 28 项集成用例、2B 第一小批 5 项用例、2B 第二小批 5 项用例全部保留，有效断言一条未动、未放宽。
- **集成测试实际注册用例数**：当前为 **43 项**（此前为 38 项）。
- **CTest 完整测试目标数量**：未触碰 `CMakeLists.txt`，未新增独立可执行测试目标，完整测试目标数量保持为 **58 项**，不混淆两者。

### 17.4 状态与严格边界声明

- **当前状态声明**：**2B 第三小批通过本轮 Debug 与 Release 自动化验收（用户手动执行并提供）**
- **严禁虚构或借用历史数据（独立记录、明确区分、不混用耗时）**：
  - 2A 完整回归历史基线：Debug 28.75 秒 / Release 24.76 秒；
  - 2B 第一小批完整回归实测：Debug 27.16 秒 / Release 24.03 秒；
  - 2B 第二小批完整回归实测：Debug 28.66 秒 / Release 23.32 秒；
  - 2B 第三小批完整回归实测（用户手动执行并提供）：Debug 29.66 秒 / Release 26.14 秒。
- **保留全部历史证据**：
  - 2A 全部实测数字与全部历史失败记录；
  - 2B 第一小批静态审查与定向测试修正历史及实测记录；
  - 2B 第二小批静态审查与 3 项最小修正过程及两配置全量验收结果完整保留（贯穿测试搜种 STOP 日志为正常分支逻辑，不作为断言失败处理）；
  - 2B 第三小批 Debug 两次中间失败记录（7 条与 4 条）及观测窗口隔离最小修正过程完整保留。
- **保留未完成事项（严禁扩大结论）**：
  1. 完整人工玩法验收（第 8.4 节清单）；
  2. 三核心与全部 12 张强化卡的综合平衡评估；
  3. 10–15 分钟单局波次曲线调优；
  4. Simulation 下电弧障碍物装配集成验证：已由补充批次通过 Debug 与 Release 自动化验收（详见第 18 节）。
  - **声明**：本轮通过仅限于 2B 第三小批定义的电弧核心、两张专属强化卡及其双顺序组合的真实战斗自动化测试；不得声明完整 2B、肉鸽第二阶段整体、整体平衡或上线准备已经完成。

### 17.5 当前 2B 第三小批状态小结

| 项目 | 状态 |
| --- | --- |
| Build A/B/C/D1/D2 构筑与图鉴一致性 | 本轮自动化测试通过（Debug 与 Release 均通过，包含选卡事件校验与 Build D1/D2 双顺序终态一致性） |
| 充能循环与跨目标切换累积 | 本轮自动化测试通过（Debug 与 Release 均通过，0->1->2->放电清零、4..6 目标无阻挡切换保持累积、次伤害不反哺、空枪不充能） |
| 实战全构筑伤害与连锁几何验证 | 本轮自动化测试通过（Debug 与 Release 均通过，A/B/C/D1/D2 真实 3 击逐发核验 340/380、次要 40、截断隔离、>150px 排除断言；辅助调用签名已同步为五参数；电弧障碍装配集成已由补充批次通过 Simulation 自动化验收，详见第 18 节） |
| 斩杀与单次结算唯一性 | 本轮自动化测试通过（Debug 与 Release 均通过，主目标放电斩杀 320hp、直击斩杀 250hp 仍放电、波次4通过无污染明确构筑实现直击斩杀与连锁双斩杀，波次缩放 33hp，存活目标证明上限 2） |
| 基准伤害 11 终值取整 | 本轮自动化测试通过（Debug 与 Release 均通过，Build A 取整为 11/4/4、Build C 取整为 11/9/4 与事件数值/实体扣血双核验） |
| 暂停冻结、波次边界清理与 reset 清除 | 本轮自动化测试通过（Debug 与 Release 均通过，局部快照消除悬空指针、受控收尾证明波次清理非自然归零、事件容器访问补齐安全守卫、有界等待捕获真实在轨弹体且同快照核验充能 1 与构筑后 reset 彻底清除） |
| 集成测试注册用例数 | **44 项**（2A 基线 28 项 + 聚焦 5 项 + 贯穿 5 项 + 电弧 5 项 + 障碍补充 1 项） |
| 完整 CTest 目标数 | **58 项**（CMake 未修改） |
| 当前代码运行状态 | **2B 第三小批及补充批次（电弧障碍阻断）均通过自动化验收（用户手动执行并提供）** |
| 整体平衡 / 人工全量验收 / 波次曲线 | 仍未完成（保留为明确待办事项，详见第 18.7 节） |

### 17.6 静态审查缺口闭环与修正记录

本轮测试在落盘过程中完成 8 项静态审查缺口的严密修正，消除虚假测试、悬空指针及假定性缺陷风险：

1. **修正目标切换场景**：
   - 之前目标水平一字排开，普通非贯穿弹瞄准后方目标时会被前方目标阻挡；
   - 现重构为具有垂直纵深的 2D 竞技场（`worldBounds = Rect{ 0.0f, 600.0f, 260.0f, 80.0f }`，玩家位于 `(0.0f, 640.0f)`），并引入 `findUnblockedArcTarget` 辅助函数利用 `segmentIntersectsRect` 动态计算活体目标与障碍物视线；
   - 确保第 4 击命中目标 A，第 5 击命中不同目标 B，第 6 击命中目标 C 触发放电；空枪子用例向 y=300 射击，弹体飞行完毕后断言 0 命中 0 伤害且充能保持 0。
2. **强化逐发开火观测与辅助参数清理**：
   - 消除原有的多发循环模糊性，定义 `ThreeShotsResult` 与 `fireThreeShotsAndVerify`；
   - 逐发核验 Shot 1（充能为 1，无放电）、Shot 2（充能递增为 2，无放电）与 Shot 3（充能归零，触发放电）；
   - 清理 `fireThreeShotsAndVerify` 中未使用的 `expectedPrimaryArcDamage`、`expectedSecondaryArcDamage`、`maxChainTargets` 参数，统一由调用方 `verifyBuildCombat` 承担具体放电事件与次要候选集几何核验。
3. **动态候选集判定与超出范围断言**：
   - 全部 5 种构筑（A/B/C/D1/D2）实战中，根据与主目标欧氏距离（<= 150px）及 ID 排序动态计算预期次要目标集合，严格按 `maximumChainTargets` 截断；
   - 宽场地超出 150px 排除子用例显式断言 `CHECK_TRUE(caseName, farEnemy != nullptr)` 且生命未受影响。
4. **障碍物遮挡责任说明与待办保留**：
   - 纠正文档中未核实的用例引用，实际底层用例为 `exercises/commercial_roguelite_combat.cpp` 中的 `checkArcRespectsObstacles`（已注册于其 `runAll()`），验证一个遮挡目标（ID 2）被排除、另一个无遮挡目标（ID 3）可命中；不使用“完全/全面覆盖”；
   - 明确本批尚未提供通过 `Simulation` 的电弧障碍装配集成证据，将“Simulation 下电弧障碍物装配集成验证”明确保留为待办事项，不因底层单模块用例存在而宣布集成覆盖完成。
5. **修正斩杀场景的构筑污染（`checkArcLinkKillsAndUniqueSettlement`）**：
   - 移除波次 2 与波次 3 盲选洗牌候选 `takeOption(sim, 0)` 的污染逻辑；
   - 通过公开接口动态定位并选取 `ArcLink` 核心、`ConcentratedDischarge` 专属卡以及中立强化卡（AmmoSystem/ArmorCore/MobilityCalibration/BallisticCalibration/FireRate），严格核验选择事件与构建参数（`damageMultiplier == 1.0`，`maximumChainTargets == 2`，`chainMultiplier == 0.40`），确保无污染；
   - 考虑波次缩放（波次 4 基础生命 30 缩放为 33），Shot 1 与 2 直击斩杀 Enemy 0 与 1（充能 1->2），Shot 3 直击斩杀 Enemy 2，放电连锁斩杀 Enemy 3 与 4（各 40 伤害），Enemy 5 证明上限 2 且满血存活（33 hp），得分 +500，3 个阵亡 ID 与 `PresentationEventType::EnemyDied` 表现事件严格 1:1 匹配；
   - 准备与选择失败均显式报错并安全退出，无静默跳过。
6. **补强波次清理因果证据与确保 reset 前真实在轨弹体（`checkArcLinkRoundingPauseAndResetCleanups`）**：
   - 基础伤害 11 取整：不仅校验快照剩余血量，还深入核验 `obs3.directHits[0].value == 11`，Build A 核验主电弧 4、次电弧 4，Build C 核验主电弧 9、次电弧 4；
   - 暂停子用例：快照绑定到本地具名变量 `const GameSnapshot snapBeforePause = sim.snapshot();`，安全获取 `t0Before->health`，彻底消除临时 rvalue 悬空指针；
   - 补强波次清理因果证据：建立受控收尾场景（基准生命 50，Shot 1 击杀 Enemy 0 充能 1，Shot 2 击杀 Enemy 1 充能 2，Shot 3 击杀 Enemy 2 且放电对 Enemy 3 造成 40 伤害后自然归零、Enemy 3 剩余 10 点生命存活；Shot 4 命中 Enemy 3 造成 100 直击伤害将其击杀并清空波次；该命中在结算帧使充能递增为 1；证明若无波次清理充能本应为 1，断言进入面板时 `panelSnap.arcCharge` 严格为 0 且 `projectiles` 为空，杜绝使用自然归零冒充波次清理证据）；
   - 保证 reset 前存在在轨弹体：选卡进入第 3 波后建立充能 1，朝远离敌人的空旷区域（y=300）射击，使用上限 120 步的等待循环捕获真实 `PlayerShot` 后立即释放开火键；在同一快照中明确核验在轨弹体（`playerProjectileCount > 0`）、非零充能（`charge == 1`）以及核心构筑参数，排除等待期间额外命中改变充能；失败显式报错退出；执行 `sim.reset()` 断言弹体清空、充能清零、核心与强化状态完全重置。
7. **补齐辅助函数调用签名**：
   - 静态审查发现 `fireThreeShotsAndVerify` 在约第 6648 行已重构为五参数 `(sim, caseName, primaryId, aim, expectedDirectDamage)`，但在 `checkArcLinkExclusiveCardsAndChainedGeometry` 的超出半径子用例中仍残留八参数调用；
   - 现已同步为五参数调用，并全文核对该函数全部调用点均已符合五参数签名，保留原有用例的范围排除、生命与放电断言。
8. **补齐事件容器索引访问安全守卫**：
   - 静态审查发现 `checkArcLinkRoundingPauseAndResetCleanups` 中，在精确数量断言 `CHECK_EQ(size, 1)` 后直接访问 `obs3.deaths[0]`、`obs3.arcDamages[0]` 与 `obs4.deaths[0]`；因 `CHECK_EQ` 不会中断执行，存在潜在越界风险；
   - 现已在索引访问前加入显式容器尺寸安全检查（`if (obs.empty()) return;`），尺寸不符合预期时在记录断言失败后安全退出，杜绝未定义行为；同时只读复查新增电弧代码，确认其余索引访问均具备尺寸检查保护。

### 17.7 2B 第三小批实测断言失败记录、归因纠正与观测窗口隔离修正

本节记录用户手动执行 2B 第三小批自动化测试所得的真实运行记录、断言失败归因纠正以及完成落盘的单发观测窗口隔离修正。

#### 17.7.1 用户手动执行 Debug 测试记录

- **第一轮实测记录（初始落盘后）**：
  - Debug 完整重新构建退出码 0；
  - 四项肉鸽定向测试 3/4 通过，总耗时 7.43 秒，退出码 8（Integration 6.12 秒，记录 7 条断言失败）：
    1. 斩杀场景波次 4 敌人数期待 6，实际 4（第 7154 行）；
    2. 取整测试 ArcDamaged 数量期待 2，实际 3（第 7312、7373 行，Build A 与 Build C 各 1 条）；
    3. 全构筑首发断言失败共 4 条（对应 Build B、Build C、Build D1、Build D2）。
- **第二轮实测记录（修正波次 4 宽度与取整期望后）**：
  - Debug 完整重新构建退出码 0；
  - 四项肉鸽定向测试 3/4 通过，总耗时 6.52 秒，退出码 8（Integration 5.29 秒，记录 4 条断言失败）；
  - **实测验证**：斩杀场景波次 4 敌人数 6 期待（第 7154 行）与取整测试 ArcDamaged 数量 3（第 7312、7373 行）已彻底修复并通过；
  - **剩余 4 条断言失败精确明细**：
    - 均位于 `exercises/commercial_roguelite_integration.cpp:6731`：`CHECK_TRUE(caseName, res.shot1.arcDischarges.empty())`；
    - 对应 `checkArcLinkExclusiveCardsAndChainedGeometry` 中 Build B（ExtendedCircuitOnly）、Build C（ConcentratedDischargeOnly）、Build D1（ExtendedThenConcentrated）、Build D2（ConcentratedThenExtended）四个构筑用例。

#### 17.7.2 根因剖析与归因纠正

1. **纠正此前“首发未命中”的错误归因**：
   - 此前分析误判为第 6668 行 `directHits` 为空；经最新实测核实，首发直击 `directHits` 实际命中成功且非空，伤害数值与目标 ID 断言全部通过；
   - 实际断言失败发生在第 6731 行：首发的 `res.shot1.arcDischarges` 容器非空。
2. **事件窗口污染根因分析**：
   - `prepareArcCombat` 在波次推进时调用 `runUntil` 与 `applyOption`；这两个辅助函数在准备循环中逐帧调用 `sim.consumeEvents()` 消费游戏事件，但**从未调用 `sim.consumePresentationEvents()` 消费表现事件**；
   - 在 Build B、C、D1、D2 中，玩家在第 2 波已经装备 `ArcLink` 核心并进行正常射击清波；在清波过程中产生的 `PresentationEventType::ArcDischarged` 表现事件持续滞留在 `Simulation` 的 `presentationEvents_` 队列中；
   - 当进入波次 3 或 4 的测试测量时，`fireArcShotAndObserve` 在首发开火步进后调用 `simulation.consumePresentationEvents()`，将准备阶段残留在队列中的历史放电表现事件作为首发事件读取并存入 `obs.arcDischarges`；
   - 导致 Shot 1 充能 0->1（无新放电）的断言 `CHECK_TRUE(caseName, res.shot1.arcDischarges.empty())` 失败；Build A 由于仅运行了无核心的第 1 波，队列中无历史电弧表现事件，因此此前正常通过。

#### 17.7.3 针对性最小修正实施

严格遵循“不修改生产代码、玩法数值、公开接口、CMakeLists.txt 或测试支持头文件，不删除、不放宽有效断言”原则，在测试辅助函数中建立严格的观测窗口边界：

1. **建立首发观测窗口边界（`fireArcShotAndObserve`，约第 6220 行）**：
   - 在确认无残留在轨玩家弹体（`playerProjectileCount == 0`）、且尚未执行本次射击步进之处，显式调用：
     ```cpp
     simulation.consumeEvents();
     simulation.consumePresentationEvents();
     ```
   - 消费并排除进入本次射击测量前由波次推进、面板选卡与幕间留存的历史残留游戏事件与表现事件，建立干净的测量基准；
   - 不推进仿真时间、不改变构筑、不清除战斗充能（充能状态安全保存在 `rogueliteCombat_` 中）、不修改生产代码 `Simulation`。
2. **事件属性界定与逐步完整采集**：
   - **准备阶段事件**：在首发测量步进前由 `runUntil` / `applyOption` 产生的所有残留事件（包括第 2 波战斗放电表现），均归入准备阶段并于窗口开启前清除；
   - **本次射击事件**：进入测量循环后，由本次射击推进步进产生的事件逐帧完整读取并由 `processEvents` 收集，不得在射击后清空队列或过滤事件。
3. **保留全部断言与诊断代码**：
   - 完整保留 Shot 1（充能 1，无伤害/无放电）、Shot 2（充能 2，无伤害/无放电）与 Shot 3（充能 0，触发放电、伤害事件、表现事件、扣血、斩杀与得分）的全部有效断言；
   - 完整保留 `fireThreeShotsAndVerify` 中的诊断输出逻辑与 `buildTag` 标识。

#### 17.7.4 观测窗口隔离最小修正完成落盘

- **修正落盘说明**：观测窗口隔离最小修正已完整落盘于 `exercises/commercial_roguelite_integration.cpp`；
- **注册用例与目标数**：集成测试用例注册数保持为 **43 项**，CTest 完整测试目标数量保持为 **58 项**；
- **生产与配置完整性**：未修改任何生产代码、玩法数值、公开接口、CMakeLists.txt、素材或测试支持头文件；
- **交付执行说明**：完成代码落盘后由用户在本地环境进行重新构建与两配置自动化运行，实测结果详见第 17.8 节。

### 17.8 2B 第三小批最终自动化验收实测结果（用户手动执行并提供）

本节记录用户手动执行并提供的 2B 第三小批最终自动化验收实测数据，以及完整的演进收敛过程。以下所有构建与测试均由用户在本地手动执行，本代理未运行构建、测试、游戏或 Git 命令，不宣称代理独立运行或核实。

#### 17.8.1 实测收敛演进历程

本批测试在真实运行中经历了严密的问题暴露、归因纠正与收敛过程：

1. **第一轮实测（初始落盘）**：
   - Debug 定向测试：3/4 通过，耗时 7.43 秒，退出码 8；
   - 记录 7 条断言失败：斩杀波次 4 敌人数期待（第 7154 行）、取整测试次目标 ArcDamaged 计数（第 7312、7373 行，各 1 条）以及 4 个构筑（Build B、C、D1、D2）的首发断言失败。
2. **第二轮实测（场景与计数修正）**：
   - 修正波次 4 竞技场宽度（80px -> 200px）与动态候选计数计算后重新测试；
   - Debug 定向测试：3/4 通过，耗时 6.52 秒（Integration 5.29 秒），退出码 8；
   - 失败数由 7 条收敛为 4 条：证实斩杀与取整用例已完全通过；
   - 精确定位并纠正错误归因：核实失败位于第 6731 行 `CHECK_TRUE(caseName, res.shot1.arcDischarges.empty())`，确认为首发测量窗口混入了准备阶段清理波次产生的 `ArcDischarged` 表现事件残留。
3. **第三轮实测（观测窗口隔离后最终全绿）**：
   - 在 `fireArcShotAndObserve` 开火前前置调用 `consumeEvents()` 与 `consumePresentationEvents()` 隔离准备阶段残留后；
   - Debug 与 Release 两配置全量测试均顺利收敛至退出码 0，四项定向测试 4/4 通过，完整回归 58/58 通过。

#### 17.8.2 本轮最终自动化实测数据

##### 1. Debug 配置实测结果
- **完整重新构建**：退出码 0；
- **四项肉鸽定向测试**：**4/4 通过**，总耗时 **5.53 秒**，退出码 0：
  - `RogueliteCatalog`：通过；
  - `RogueliteProgression`：通过；
  - `RogueliteCombat`：通过；
  - `RogueliteIntegration`：通过（注册 43 项用例全部通过）；
- **完整回归测试**：**58/58 通过**，总耗时 **29.66 秒**，退出码 0。

##### 2. Release 配置实测结果
- **完整重新构建**：退出码 0；
- **四项肉鸽定向测试**：**4/4 通过**，总耗时 **2.27 秒**，退出码 0：
  - `RogueliteCatalog`：通过；
  - `RogueliteProgression`：通过；
  - `RogueliteCombat`：通过；
  - `RogueliteIntegration`：通过（注册 43 项用例全部通过）；
- **完整回归测试**：**58/58 通过**，总耗时 **26.14 秒**，退出码 0。

#### 17.8.3 回归执行环境方案说明

- **执行方案**：完整回归按本轮提供给用户的方案执行，在 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量，并在 `finally` 块中恢复；
- **说明**：此为用户采用的执行方案，不声称代理独立核实该环境。

#### 17.8.4 历史批次横向对比

| 批次 / 阶段 | 集成用例数 | CTest 目标数 | Debug 定向耗时 | Debug 完整回归耗时 | Release 定向耗时 | Release 完整回归耗时 | 退出码 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 2A 通用强化卡基线（第 14.6 节） | 28 项 | 58 项 | 2.43s | 28.75s | 1.80s | 24.76s | 0 | 通过 |
| 2B 第一小批（聚焦，第 15.5 节） | 33 项 | 58 项 | 2.62s | 27.16s | 1.83s | 24.03s | 0 | 通过 |
| 2B 第二小批（贯穿，第 16.6 节） | 38 项 | 58 项 | 4.97s | 28.66s | 1.89s | 23.32s | 0 | 通过 |
| 2B 第三小批（电弧，本节实测） | 43 项 | 58 项 | 5.53s | 29.66s | 2.27s | 26.14s | 0 | 通过 |
| **补充批次（电弧障碍，第 18 节）** | **44 项** | **58 项** | **2.51s** | **11.43s** | **0.76s** | **8.75s** | **0** | **通过** |

注：
1. 贯穿测试中的搜种 `STOP` 日志输出属于搜索循环退出条件的正常分支逻辑，不作为断言失败处理；
2. 以上列出的最终完整回归耗时均小于 30 秒；这些实测结果不证明耗时单调变化，也不证明不存在潜在死锁；
3. 本轮补充批次耗时单独登记，不覆盖历史批次数据；不将耗时下降归因为性能优化，当前没有相关证据。

#### 17.8.5 验收结论、范围界定与待办保留

- **验收结论**：**2B 第三小批通过本轮 Debug 与 Release 自动化验收。**
- **严格范围界定**：
  - 本轮通过**仅限于** 2B 第三小批定义的电弧核心（`ArcLink`）、两张专属强化卡（`ExtendedCircuit`、`ConcentratedDischarge`）及其双顺序组合（Build A、Build B、Build C、Build D1、Build D2）的真实战斗自动化测试；
  - 覆盖充能循环（0->1->2->0）、多目标无阻挡切换累积、次伤害不反哺充能、空枪不充能、连锁几何半径（$\le 150\text{px}$）与上限截断、基准伤害 11 取整（11/4/4 与 11/9/4）、直接与放电斩杀独立单次结算、暂停冻结、波次清波结算清理与 reset 重置清除；
  - **严禁扩大结论**：本轮自动化通过不代表完整 2B、肉鸽第二阶段整体、整体平衡或上线准备已经完成。
- **保留未完成事项（待办清单）**：
  1. **Simulation 级别电弧障碍物装配集成验证**：已由补充批次通过 Debug 与 Release 自动化验收（详见第 18 节）；
  2. **完整人工视觉、玩法与手感验收**：涵盖闪电链特效连线视觉、打击感、数值反馈及第 8.4 节人工玩法验收清单；
  3. **综合平衡评估**：涵盖 3 个核心与全部 12 张强化卡的数值强度平衡；
  4. **单局节奏与曲线调优**：10–15 分钟单局波次难度曲线与节奏调优。
- **执行纪律与说明**：
  - 以上所有数据均来自用户手动执行并提供，代理未执行任何构建、测试、游戏或 Git 操作，未进行独立核实；
  - 本轮结论不使用“彻底杜绝所有缺陷”或“已验证/确保稳定”等绝对化或暗示代理运行的词汇。

## 18. 补充批次：通过 Simulation 验证真实地图障碍阻断电弧连锁（通过本轮 Debug 与 Release 自动化验收，用户手动执行并提供）

### 18.1 目标与完整证据链

本补充批次旨在闭环此前明确保留的“Simulation 级别电弧障碍物装配集成验证”，建立真实游戏循环链路的证据：
1. **真实地图障碍物**：使用合法地图中的真实静态障碍物边界，确认矩形障碍参与 `Simulation` 的生命周期与碰撞拓扑；
2. **Simulation 装配与传递**：验证 `Simulation::dischargeArc` 正确提取 `obstacles_` 的包围盒集合写入 `RogueliteArcRequest.obstacles` 并传递给战斗系统；
3. **战斗系统电弧视线筛选**：验证 `RogueliteCombatSystem::dischargeArc` 依据与主目标的视线相交检测（`segmentIntersectsRect`），将连线穿透障碍物的候选目标排除，且不占用连锁名额；
4. **真实伤害、生命与表现事件**：
   - 验证放电表现事件 `ArcDischarged` 仅生成于未阻挡目标；
   - 验证游戏事件 `ArcDamaged` 仅分发给主目标及未阻挡次目标；
   - 验证被阻挡次目标生命值 100% 未受损、0 伤害事件、0 表现事件；
   - 验证未阻挡次目标正常受到 40 点连锁伤害。

### 18.2 场景几何设计、弹体物理与名额证明约束

测试建立了严格的几何场景、弹体真实物理扫掠与名额排他性约束：
- **地图与障碍选取**：
  - 使用默认 Legacy 地图中的 Obstacle 0（矩形包围盒 `Rect{ 180.0f, 120.0f, 140.0f, 28.0f }`，横向范围 180..320，纵向范围 120..148）；
  - 配置有效世界边界 `worldBounds = Rect{ 120.0f, 60.0f, 260.0f, 150.0f }`，将障碍物完整包含在视界与生成区域内；
  - 玩家初始位置设为 `Vec2{ 130.0f, 165.0f }`，位于障碍物左下方。
- **真实弹体直击几何核验**：
  - 根据局部 `GameplayConfig` 提取实际弹体尺寸（`playerProjectileSize`，半尺寸 $r = 4.0\text{px}$）；
  - 依据发射逻辑，初始弹体中心为玩家中心加半尺寸偏移（`projStartCenter = playerCenter + r`），发射方向由玩家中心指向目标中心；
  - 对障碍物与其他全部存活敌人包围盒实施半尺寸外扩（`inflateRect(bounds, r)`），通过 `sweptPointContact` 独立核验主目标确为整条发射轨迹上最早接触的对象；
  - **排除同刻接触歧义**：生产碰撞在同刻接触时优先判定障碍物，敌人之间按实体编号排序。为确保所选主目标候选唯一且最早被直击，测试几何核验约束规定：对障碍物与其余存活敌人，只要接触参数非负且小于等于主目标（`contact >= 0.0f && contact <= primContact`），即判定有遮挡并拒绝该候选。
- **目标分类与两名额证明约束**：
  - **主目标（Primary）**：经真实弹体扫掠核验为唯一最早接触，可被直击弹体击中；
  - **被阻挡次目标（Blocked Secondary）**：距主目标欧氏距离 $\le 150\text{px}$（基础连锁半径），且与主目标的连线穿透 Obstacle 0；
  - **无遮挡次目标（Unblocked Secondary）**：距主目标欧氏距离 $\le 150\text{px}$，且与主目标的连线无障碍物阻挡；
  - **双名额排他证明与排序对齐**：
    有效场景要求至少包含 1 个被阻挡次目标与至少 2 个无遮挡次目标。候选排序规则完全对齐生产 `arcTargetPrecedes`：距离平方精确比较，不相等按距离平方升序，完全相等按 `EntityId` 升序：
    $$\text{distSq}(\text{Blocked}) < \text{distSq}(\text{Unblocked}_0) \quad \text{且} \quad \text{distSq}(\text{Blocked}) < \text{distSq}(\text{Unblocked}_1)$$
    两个无遮挡次目标按基础核心上限 2 截断。被阻挡次目标比两个预期连锁目标都近，证明其未被命中纯粹由障碍物视线筛选排除，而非因超出半径或连锁名额被更近目标占满。若只有 1 个无遮挡次目标，不能证明“不占用两个连锁名额”，测试搜索会判定不通过并跳过。
- **种子搜索与正式证据隔离说明**：
  - 候选种子 39（`seed = 20569845`）仅作为设计推导启发式的优先搜索顺序，不作为已验证运行证据；
  - 搜索与正式测试使用完全相同的配置与准备路径；
  - 正式测试在具名 `initSnap` 上重新计算几何与距离平方，核对搜种所得实体编号，不沿用搜索阶段缓存数据作为正式证据。

### 18.3 真实构筑与单发逐发推进验证

1. **开火前构筑与前置条件核验**：
   - 构造 `Simulation`，推进波次 1，在核心选择面板通过公开接口选取基础电弧核心 `ArcLink`；
   - 开火前在 `initSnap` 上显式核验：`selectedCore == ArcLink`，`arcLink.enabled == true`，`damageMultiplier == 1.0`，基础伤害 100，主目标倍率 0.40，次目标倍率 0.40，连锁半径 150，最大次目标数 2，`arcCharge == 0`；
   - 核验主目标生命 $> 340$、次目标生命 $> 40$，确保全过程无阵亡。
2. **3 发逐发充能与放电循环（0 -> 1 -> 2 -> 0）**：
   - **Shot 1 (充能 0 -> 1)**：主目标受 100 直击伤害，充能升为 1，无放电表现事件，次要目标均不受伤害；
   - **Shot 2 (充能 1 -> 2)**：主目标受 100 直击伤害，充能升为 2，无放电表现事件，次要目标均不受伤害；
   - **Shot 3 (充能 2 -> 0 触发放电)**：
     - 主目标受 100 直击伤害 + 40 电弧伤害，累计扣除 340 生命；
     - 充能归零（`arcCharge == 0`）；
     - 生成恰好 2 个 `PresentationEventType::ArcDischarged` 表现事件，逐事件核验 `targetId` 对应两个预期次目标、`sourceId` 为 `playerEntityId`（通过显式包含 `core/EntityId.h` 获取，修复 `PlayerSnapshot` 无 `id` 字段问题）、`value == 40`、`hasEndPosition == true`、`position` 为主目标中心、`endPosition` 为对应次目标中心；
     - 生成恰好 3 个 `GameEventType::ArcDamaged` 伤害事件（主目标 1 个，两个次目标各 1 个，值均为 40）；
     - 两个预期次目标实际扣血各 40；
     - 被阻挡目标在三发全过程中均无直接命中、无 `DamageApplied`、无 `ArcDamaged`、无指向它的 `ArcDischarged`，生命值 100% 保持不变；
     - 所有目标存活，得分不变，无死亡事件。
3. **射击结束状态**：
   - 验证单发测量结束后在轨弹体清空（`playerProjectileCount == 0`），充能归零（`arcCharge == 0`）。

### 18.4 用例注册与当前状态

- **新增测试用例**：`checkArcLinkObstacleBlockingThroughSimulation`
- **注册位置**：`exercises/commercial_roguelite_integration.cpp` 中 `runAll()`，紧随 `checkArcLinkRoundingPauseAndResetCleanups`；
- **集成测试用例总数**：由 43 项递增为 **44 项**；
- **CTest 完整测试目标数**：保持为 **58 项**（未修改 CMakeLists.txt，明确区分两者）；
- **当前状态**：**通过本轮 Debug 与 Release 自动化验收（用户手动执行并提供）**。
  - 本轮代理严格遵守授权限制，未执行任何构建、测试、游戏或 Git 命令；
  - 测试结果均由用户在本地环境手动执行并提供，两配置全量自动化回归详见第 18.6 节。

### 18.5 补充批次静态审查最小修正记录

在补充批次测试代码落盘后，经严格静态代码审查实施了以下三项最小修正：
1. **修复不存在的玩家快照字段**：`PlayerSnapshot` 无 `id` 字段，测试显式包含 `core/EntityId.h`，并将 `ArcDischarged` 表现事件来源核验修正为已定义的 `playerEntityId`（禁止修改生产接口或为快照新增字段）；
2. **排除同刻接触歧义**：在 `evaluateArcObstacleGeometry` 中，针对障碍物与其他存活敌人的扫掠接触判定由 `< primContact` 调整为 `<= primContact`，消除生产碰撞在同刻接触时优先判定障碍物及按实体编号排序带来的非唯一接触歧义，确保所选主目标唯一且最早被直击；
3. **对齐生产候选排序规则**：将候选排序（`compareCandidate`）及正式测试现场核验中的“同距”逻辑，由浮点差值容差（`fabs <= 0.0001`）对齐为生产 `arcTargetPrecedes` 的精确比较：距离平方不相等按距离平方升序，完全相等（`==`）时按 `EntityId` 升序。

以上修正均在未运行构建、测试、游戏或 Git 命令的前提下完成，未虚构任何编译或测试失败记录；全部历史实测数据保持独立完整；修正后代码已由用户手动完成两配置全量自动化验收（详见第 18.6 节）。

### 18.6 最终自动化验收实测数据（用户手动执行并提供）

本节记录用户手动执行并提供的补充批次最终自动化验收实测数据。本代理未运行构建、测试、游戏或 Git 命令，不宣称代理独立运行或核实。

#### 1. Debug 配置实测结果
- **重新构建**：退出码 0；
- **四项肉鸽定向测试**：**4/4 通过**，总耗时 **2.51 秒**，退出码 0：
  - `RogueliteCatalog`：通过；
  - `RogueliteProgression`：通过；
  - `RogueliteCombat`：通过；
  - `RogueliteIntegration`：通过（注册 44 项用例全部通过）；
- **完整回归测试**：**58/58 通过**，总耗时 **11.43 秒**，退出码 0。

#### 2. Release 配置实测结果
- **重新构建**：退出码 0；
- **四项肉鸽定向测试**：**4/4 通过**，总耗时 **0.76 秒**，退出码 0：
  - `RogueliteCatalog`：通过；
  - `RogueliteProgression`：通过；
  - `RogueliteCombat`：通过；
  - `RogueliteIntegration`：通过（注册 44 项用例全部通过）；
- **完整回归测试**：**58/58 通过**，总耗时 **8.75 秒**，退出码 0。

#### 3. 回归执行环境方案说明
- **执行方案**：完整回归按提供给用户的方案执行，在项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量，并通过 `finally` 恢复；
- **说明**：此为用户采用的执行方案，不声称代理独立核实该环境。

#### 4. 耗时说明与独立登记原则
- 本轮补充批次耗时单独登记，不覆盖历史批次数据；
- 不将耗时下降归因为性能优化，当前没有相关证据。

### 18.7 验收范围限定与保留待办事项

#### 1. 严格验收范围限定
本轮新增证据严格限定于 `checkArcLinkObstacleBlockingThroughSimulation`：
- 通过真实 `Simulation`、真实地图障碍及公开接口选取基础 `ArcLink` 核心；
- 三发直击与 0→1→2→0 充能循环；
- 半径内更近的被遮挡目标未受伤害、未产生连锁表现事件；
- 两个无遮挡目标正常占用连锁名额；
- 伤害事件、表现事件端点、实体扣血、无死亡及得分不变；
- 射击结束后无在轨玩家弹体、充能归零。

**明确结论界定**：仅将“Simulation 层电弧障碍装配集成验证”从待运行更新为本轮验收通过。不得外推为所有场景正确、肉鸽第二阶段整体完成或达到上线标准。

#### 2. 保留事项与未完成待办清单
- **完整保留此前 43 项用例对应的历史通过数据、失败记录与静态修正记录**；
- **明确保留的未完成待办事项**：
  1. **完整人工视觉、玩法与手感验收**：涵盖闪电链特效连线视觉、打击感、数值反馈及第 8.4 节人工玩法验收清单；
  2. **综合平衡评估**：涵盖 3 个核心与全部 12 张强化卡的数值强度平衡；
  3. **单局节奏与曲线调优**：10–15 分钟单局波次难度曲线与节奏调优。




---

## 19. 新版肉鸽关卡第一批：版本基础＋普通近战主动攻击

**状态：新版肉鸽第一批通过本轮Debug与Release自动化验收，结果由用户手动执行并提供；新版启动及初步试用反馈正常。**

本节记录本批的落盘内容、历史构建与测试演进历程、最新两配置自动化验收实测数据，以及用户手动启动初步试用反馈。此前全部历史实测证据（2A、2B 第一/二/三小批、电弧障碍装配补充批次的 Debug/Release 实测数据）继续独立保留、明确区分、未被取代。代理未独立运行构建、测试、游戏或任何 Git 命令，所有数据均由用户手动执行并提供。

### 19.1 内容版本基础

新增 `src/core/RogueliteContentVersion.h`：

```
Original = 1, Extended = 2
```

- `GameplayConfig::rogueliteContentVersion` 默认为 `Original`，因此所有既有调用方、
  旧回放与既有回归测试行为逐字不变；
- 唯一启用闸门是 `rogueliteContentVersionIsExtended(ruleset, version)`：只有
  `ruleset == Roguelite` 且内容版本为 `Extended` 时才返回 true；
- **Legacy 即使调用方传入 Extended 也不启用新版行为**，`effectiveRogueliteContentVersion`
  把 Legacy 规范化为 `Original`，快照与回放记录同样规范化。

内容版本**不是** `GameplayConfig` 的完整序列化，也不宣称任意自定义测试配置都能跨版本复现。
版本 2 本轮仍处于开发中：增援、精英与 Boss 均未实现。

### 19.2 本批实现范围与明确排除项

本批**仅**实现“新版普通近战主动攻击”。以下内容属于后续批次，本轮**未实施**：

- 新版射手碰撞规则与射击预警（第二批）；
- 增援、精英与 Boss；
- 核心、强化卡、敌人数、波次节点、血量、速度或回血规则的任何调整。

### 19.3 普通近战规则实现

新增独立模块 `src/core/RogueliteMeleeAttackSystem.h/.cpp`，由 `Simulation` 接入，
未把状态机堆进 `Simulation.cpp`，也未重构 `Enemy.h`。

仅作用于新版普通 `Chaser`（`Simulation::usesActiveMeleeAttack`）：

1. 取消碰撞自毁与被动接触伤害；
2. 玩家中心距敌人中心 ≤ 72 像素且视线无遮挡时进入前摇；
3. 攻击方向在前摇开始时锁定，不跟随玩家旋转；
4. 追击 → 前摇 0.35s → 挥击 0.10s → 收招 0.70s → 追击；
5. 前摇、挥击、收招期间敌人停步（`MeleeAttackTuning::holdsPositionDuring`）；
6. 前摇结束进入挥击时**仅结算一次**：72 像素内 + 锁定方向正前方 120 度扇区 +
   视线无遮挡，满足才通过 `Player::takeDamage` 造成伤害；
7. 伤害复用 `scaledEnemyDamage(config_.enemyContactDamage, wave)`，
   **未新增倍率、未修改任何数值**；
8. 无论命中、落空或被无敌时间拒绝，本次挥击都**不会在后续帧重复尝试**
   （`strikeSpent` 一次性消耗）；
9. 攻击后敌人继续存活，死亡仍由 `applyEnemyDamage` 统一结算；
10. 离开范围、绕到背后或隔着障碍均可躲避；
11. 正常伤害事件、`PlayerDamaged` 表现事件与 `rogueliteCombat_.recordBreak()`
    保持一致；**未实际造成伤害时（含无敌拒绝）不打断构筑**；
12. 中心重合不归一化零向量：使用 `lastValidDirection`，无有效朝向时固定使用
    `(1,0)`；重合玩家视为在攻击范围内，仍必须等待前摇；
13. 暂停冻结全部攻击计时（依赖 `step` 的暂停提前返回）；死亡、清波与 `reset`
    分别通过 `forget()`、`reset()` 与构造 `reset()` 清理状态；
14. 贴身分离只移动敌人、不推挤玩家：基于真实 AABB 重叠量推导四个正交候选位移向量
    （MTV 最小位移优先），候选排序采用严格弱序精确判定（`a.distance != b.distance ? a.distance < b.distance : a.priority < b.priority`），
    距离相同时按固定确定性优先级（Up → Right → Down → Left）裁决；候选必须满足不与玩家碰撞、处于世界边界内、
    细长障碍扫掠无阻挡、不与其他存活敌人重叠（`Enemy::trySeparate` 仅保留 5 参数强约束接口，移除冗余重载）；
    若所有候选均不合法则容忍暂时重叠，重叠本身不产生被动伤害；前摇开始后敌人停步（`holdsPosition`），不通过分离改变攻击位置。

### 19.4 只读快照与可视化

`GameSnapshot` 新增 `rogueliteContentVersion`；`EnemySnapshot` 新增
`meleeAttackPhase`、`meleeLockedDirection`、`meleePhaseProgress`，全部只读。

`SdlGameRenderer.cpp` 使用现有 SDL 绘制能力（`SDL_RenderGeometry` 与
`SDL_RenderDrawLinesF`）绘制红色扇区轮廓与方向提示，**未新增图片、字体或外部素材**：
前摇显示红色扇区并随进度加深，挥击显示短暂攻击反馈，收招不显示危险预警。
旧版画面保持原有行为（未进入新版时相位恒为 Pursuing，绘制分支整体跳过）。

### 19.5 回放格式升级 4 → 5

- `ReplayTape::currentVersion` 由 4 升为 5；
- 保留 `RULESET` 字段，在 `RULESET` 与 `FIXED_DT` 之间新增 `CONTENT_VERSION`；
- 新格式必须明确写入 1 或 2；缺失、重复（重复标签会落到 `FIXED_DT` 校验并被拒绝）
  与未知值一律拒绝；
- **Legacy 只能记录内容版本 1**（写入与读取两侧均规范化）；
- 读取格式 1–3 仍恢复 Legacy 并置内容版本 1；读取格式 4 保留原 `RULESET`
  并自动置内容版本 1；
- 读取失败不修改调用方原有 tape：读取全程构造 `candidate`，仅在全部校验通过后
  整体赋值（非破坏性读取已在测试中全面验证）。

新增测试不止验证字符串往返：`checkRestoredVersionChangesSimulationBehaviour`
把恢复出的 ruleset 与内容版本用于构造真实 `Simulation`，验证原版与新版实际走
不同近战行为。

### 19.6 开发试用入口

在 `src/main.cpp`、`src/GameApplication.h` 与 `src/GameApplication.cpp` 中已完整实现
命令行试用参数解析与透传：

- 支持 `--smoke-test` 与 `--roguelite-content-version=1|2`；
- 传 `--roguelite-content-version=1` 时指定原版肉鸽内容（Original）；
- 传 `--roguelite-content-version=2` 时启用新版肉鸽扩展内容（Extended）；
- 未指定时默认使用原版肉鸽内容（Original），默认入口与行为完全保持不变；
- 严格校验 `--roguelite-content-version`：缺失取值（`--roguelite-content-version`）、空值（`--roguelite-content-version=`）、重复指定或非法数值均输出错误至 `std::cerr` 并以非零退出码（1）拒绝启动；
- 保持向后兼容性，对其他未知/无关参数不进行全局拦截；
- `runNeonSiege` 接收内容版本并写入正式生产 `GameplayConfig`，供 `Simulation` 在整个生命周期中保持。

### 19.7 新增测试与注册情况

新增测试目标 `CommercialRogueliteEncounters`（`exercises/commercial_roguelite_encounters.cpp`），
CTest 名称 `RogueliteEncounters`，链接 `neon_core`，MSVC 选项 `/W4 /permissive- /utf-8`
与现有肉鸽测试一致。完整 CTest 目标数预期由 58 增至 59。

用例共注册 27 项，全部使用公开接口与真实 `Simulation` / `RogueliteMeleeAttackSystem`，
严格区分纯模块级状态机单测与真实 Simulation 集成测试：

1. `checkDefaultConfigurationStaysOriginal`：默认配置维持原版肉鸽；
2. `checkLegacyIgnoresExtendedContent`：Legacy 忽略 Extended 且规范化为 Original；
3. `checkOriginalRogueliteKeepsPassiveContact`：原版肉鸽保持被动接触伤害；
4. `checkExtendedChaserDoesNotSelfDestructOnContact`：新版 Chaser 接触不自毁；
5. `checkNoDamageBeforeWindupCompletes`：前摇阶段完全不造成伤害；
6. `checkFrontStrikeLandsOnceAndRecoveryDoesNotRepeat`：完整观测单轮前摇→挥击→收招循环，验证第 1 波精确字面值 10 点伤害，产生 1 条 DamageApplied 游戏事件与 1 条 PlayerDamaged 表现事件，完整观测收招阶段至结束且期间 0 额外伤害，收招完成后平滑回到 Pursuing；
7. `checkRecoveryPhaseDealsNoDamage`：完整收招周期内 0 额外伤害；
8. `checkLockedDirectionDoesNotRotate`：前摇锁定攻击朝向，不跟随玩家转动；
9. `checkMeleeModuleDodgeScenarios`：模块级单测，验证脱离 72px 范围、绕出 120° 扇区、视线遮断 3 种落空场景，修正时序为满 0.45s（0.35s 前摇 + 0.10s 挥击）后断言进入 recover，且收招期贴近不触发补刀；
10. `checkMeleeSimulationRangeDodge`：真实 Simulation 集成测试，按帧捕获 Windup 向 Strike 的相邻帧相变（不以首次看见 Recover 替代挥击帧），独立验证距离 > 72.0f 且 0 伤害、0 伤害事件、0 表现事件；等到 Recover 阶段后玩家回走靠近（<= 72px），并在同一次未结束的 Recover 快照中证明满足距离 <= 72px、正面 120° 扇区、视线无遮挡，核验无滞后补刀且零事件；
11. `checkMeleeSimulationArcDodge`：真实 Simulation 集成测试，按帧捕获 Windup 向 Strike 的相邻帧相变，测试内纯向量点积独立断言点积 < 0.5（严格处于 120° 扇区外）且距离仍在 72px 内，0 伤害、0 伤害事件；等到 Recover 阶段后令玩家沿闪避路径逆向返回（`returnDir = 0.6*lock - 0.8*perp`），消除横向偏移并在该次未结束的 Recover 快照中证明重新满足距离 <= 72px、正面 120° 扇区、视线无遮挡，核验无补刀且零事件；
12. `checkMeleeSimulationObstacleLoSDodge`：真实 Simulation 集成测试，在真实地图障碍环境（BrokenDistrict / SplitCorridors）中避入掩体，按帧捕获 Windup 向 Strike 的相邻帧相变，独立断言距离与扇区原本合法、仅由障碍物阻断视线（hasLineOfSight == false），0 伤害、0 伤害事件；等到 Recover 阶段后令玩家移出掩体，并在该次未结束的 Recover 快照中证明满足距离 <= 72px、正面 120° 扇区、视线恢复无阻挡，核验无补刀且零事件；
13. `checkCoincidentCenterStaysFinite`：模块级单测，玩家与敌人中心重合时不产生 NaN/Inf，锁定朝向保持单位长度，显式观测首个完整攻击周期，在第 21 步（0.35s 前摇完成瞬间）精确量化断言结算且仅结算 1 次；
14. `checkCoincidentCenterStaysFiniteInSimulation`：真实 Simulation 集成测试，在前摇停步期间玩家主动贴入敌人中心（重叠/近重合），断言快照中锁定朝向在 Simulation 步进下严格保持有限值、非零且保持单位长度；
15. `checkPauseFreezesAttackTimers`：暂停期间攻击相位与进度严格冻结；
16. `checkResumeContinuesTheAttack`：发送 pausePressed 恢复后验证相位进度严格推进、前摇/挥击期间停步保持位置、并在完成周期后平滑回归 Pursuing，移除同义反复断言；
17. `checkResetClearsAttackState`：模块级显式周期观测加真实 Simulation `resetWithSeed` 测试，验证重置后攻击相位恢复 Pursuing、朝向与进度归零；
18. `checkDeathClearsAttackState`：模块级单测加真实 Simulation 武器击杀测试，在前摇期间由玩家武器瞄准开火击杀，验证记录 EntityDied 游戏事件、EnemyDied 表现事件，且敌人从活体列表中移除无残留近战状态；
19. `checkMultiWaveMeleeStateReset`：真实 Simulation 多波次清波状态清理测试（maximumWaves=2），将局部敌人生命设为 10（单发致死），在单步模拟前实时记录目标是否存活且处于 Windup（逐帧前置判定，非累积标志），仅当该步产生对应目标的 EntityDied 致命事件时，断言该步前置状态处于 Windup；捕获并断言直接命中 ProjectileHit、消亡 EntityDied 与表现事件 EnemyDied，捕获第 1 波 WaveCompleted 事件；确认进入核心升级面板且候选合法后再选卡，推进至第 2 波，验证新生成的第 2 波 Chaser 近战状态完全重置为 Pursuing、进度 0、朝向默认 (1,0)，不继承上一波状态；
20. `checkInvulnerableRejectionDoesNotRetry`：模块测试验证单周期一次结算；真实 Simulation 完整多波次（maximumWaves=3）测试：Wave 1 清波 -> 核心面板动态查找并选中 ArcLink -> 验证 selectedCore == ArcLink 与 arcLink.enabled -> 进入 Wave 2 -> 观察真实 PlayerShot 与命中建立真实构筑充能 (arcCharge > 0) -> 场上弹体清空 -> 承受合法初击进入无敌期，对照断言非无敌受击清零充能 (arcCharge == 0) -> 在无敌期内再次开火观察真实 PlayerShot 并重新建立充能 -> 调整无敌时长为 1.40s 使第二次 Windup 向 Strike 结算时玩家仍处于无敌期，且在进入 Recover 后无敌时间结束 -> 结算瞬间验证距离、扇区、视线均满足（排除几何落空），断言 0 伤害、0 事件、arcCharge 未被重置 -> 无敌结束时明确断言敌人仍处于同一次 Recover -> 仅观察至该次 Recover 结束（不混入下一轮攻击），全程采集事件核验无滞后补刀；
21. `checkSeparationKeepsBodiesLegalAndDoesNotMoveThePlayer`：消除假阳性与解决可达性：在前摇/停步期间通过真实玩家输入主动移入敌人包围盒，明确记录真实重叠，验证停步期间敌人不被分离位移；保持玩家位置（输入零位移），以 120 步等待预算充分覆盖收招循环，在同一攻击收招结束、敌人恢复移动（Recover -> Pursuing）的那一步观察分离；步进前后锁定同一敌人 ID；验证玩家未被推挤位移（位移严格为 0）、敌人发生分离推开、重叠完全消除、位置合法（在世界边界内且未入障碍）；通过对比计算证明普通追击移动仍将保持碰撞重叠，确证实际生效的是额外分离位移；
22. `checkAuthoredMeleeTuning`：核验 0.35s / 0.10s / 0.70s、72px、120 度等核心策划常数；
23. `checkVersionFiveRoundTripsBothContentVersions`：版本 5 回放往返保持版本 1 与版本 2 内容版本；
24. `checkLegacyTapeOnlyRecordsOriginal`：Legacy 回放强制规范化为版本 1；
25. `checkOlderFormatsRestoreAsOriginalContent`：格式 1、2、3、4 分别完整解析并正确恢复为 Original 内容；
26. `checkInvalidContentVersionsAreRejected`：构造包含多帧不同 tick、movement、aim 及按键状态的非空 frames 列表，验证缺失、重复、未知及零版本被拒绝时原 tape 的所有字段及所有 frame 字段均非破坏性保持原样；
27. `checkRestoredVersionChangesSimulationBehaviour`：回放恢复的内容版本注入真实 Simulation，验证原版肉鸽碰撞产生伤害且敌人接触自毁，而新版肉鸽主动攻击且敌人存活，行为存在实质差异。

### 19.8 静态检查结果与已知风险

#### 19.8.1 用户 Debug 构建实测与编译修正记录
用户在本地手动执行了重新配置与 Debug 完整构建（代理未运行构建或命令）：
- **CMake 重新配置**：退出码 0；
- **Debug 完整构建**：退出码 1；
- **主错误（C3615）**：`src/core/RogueliteContentVersion.h` 约第 40、50 行中，`rogueliteContentVersionIsExtended` 与 `effectiveRogueliteContentVersion` 声明为 `constexpr`，但其内部调用的 `gameplayRulesetIsRoguelite` 未声明为 `constexpr`，导致 MSVC 报出 C3615（`constexpr function cannot result in a constant expression`）；
- **编译警告（C4100，2 条）**：`src/core/RogueliteMeleeAttackSystem.cpp` 约第 113–114 行中，`step` 函数形参 `inStrikeRange` 与 `inStrikeArc` 未被使用，产生未引用形参警告 C4100；
- **测试执行状态**：尚未执行本批测试。

针对上述构建实测问题，实施最小编译修正：
1. **修复 C3615**：保留 `rogueliteContentVersionIsExtended` 与 `effectiveRogueliteContentVersion` 的 `constexpr`/`noexcept` 声明，将内部规则集判断直接替换为 `ruleset == GameplayRuleset::Roguelite`，两个函数均已修复，不修改 `GameplayRuleset.h`，保持原有分支语义；
2. **消除 C4100 警告**：在 `RogueliteMeleeAttackSystem.cpp` 的 `step` 函数实现中省略 `/*inStrikeRange*/` 与 `/*inStrikeArc*/` 形参名称，保持参数类型、顺序与调用接口完全不变，不修改挥击结算规则。

#### 19.8.2 此前静态返工与测试证据链补齐记录
已完成静态返工与代码修正，重点补齐测试证据链并消除执行假阳性与编译隐患：
1. **消除编译与标准问题**：
   - **枚举断言编译修复**：`CHECK_EQ` 内部调用 `std::to_string`，在 C++17 下不支持作用域枚举 `enum class MeleeAttackPhase`；全面替换为 `CHECK_TRUE(caseName, actual == expected)`（约第 1025、1251、1633、2255、2804 行），全文复查确认无其他枚举直接参与 `CHECK_EQ`/`CHECK_NE`，不修改公共测试支持头文件；
   - 全文替换不存在的 `snapshot.player.center()` 调用，在测试内提供纯计算辅助函数 `playerCenter(const PlayerSnapshot&)` 与 `enemyCenter(const EnemySnapshot&)`，禁止修改生产接口；
   - 项目严格遵循 **C++17** 标准，移除全部 `InputCommand{ .movement = ... }` 等指定成员初始化（C++20 特性），统一采用 `makeMoveCommand`、`makeAimCommand`、`makeSelectCommand` 辅助函数；
   - 显式包含 `core/LineOfSight.h` 与 `<algorithm>`。
2. **躲避测试相邻帧相变捕获与 Recover 内重回有效攻击位置验证**：
   - 严格捕获同一敌人的 Windup -> Strike 相邻帧转换，禁止以首次看见 Recover 替代挥击结算帧；
   - 挥击时独立验证几何条件（超距 / 扇区外 / 视线遮挡）与零伤害、零事件；
   - 明确等到进入 Recover 阶段，再执行重新靠近或绕回动作；
   - **修复角度躲避返回轨迹**（`checkMeleeSimulationArcDodge`）：针对闪避方向 `-0.6*lock + 0.8*perp` 在 21 帧内产生的约 67.2px 横向偏移（已超出 120° 扇区在 72px 内允许的最大 62.35px 横向偏移），将返回输入由单一 `lock` 前进改为沿闪避路径逆向返回（`0.6*lock - 0.8*perp`），在 Recover 早期平滑消除横向偏移并重新同时满足距离 <= 72px、正面 120° 扇区与视线清晰，断言 0 额外伤害；
   - 在同一次 Recover 尚未结束的快照中，证明玩家重新满足距离 <= 72px、位于锁定朝向正面 120° 扇区、视线无遮挡；
   - 核验无补扣伤害、无伤害游戏事件、无 PlayerDamaged 表现事件。
3. **分离测试实际可达性与机制区分**：
   - 在前摇/停步期间通过真实玩家输入主动移入敌人包围盒，明确记录真实 AABB 重叠，验证停步期间敌人不被分离位移；
   - **放宽分离恢复移动等待预算**（`checkSeparationKeepsBodiesLegalAndDoesNotMoveThePlayer`）：敌人经历 Windup(21) + Strike(6) + Recover(42) 共 69 步，前摇早期贴近需等待超过 60 步才结束收招；将等待循环上限由 60 步调整为 120 步，彻底消除偶发超时风险，仍维持在 Recover -> Pursuing 转换的第一步立即捕获并验证分离；
   - 保持玩家位置（零输入位移），在同一次攻击收招结束、敌人恢复移动（Recover -> Pursuing）的瞬态步进中观察分离；
   - 步进前后锁定同一敌人 ID；
   - 验证玩家位移严格为 0 未被推挤、敌人发生分离推开、重叠完全消除、敌人位置处于世界边界内且未入障碍；
   - 区分普通追击移动（其位移方向靠近玩家，仍将保持碰撞重叠）与额外分离位移，确证分离机制真实生效。
4. **无敌期拒止测试同攻击追踪与精确时序**：
   - 单发射击通过单步等待真实观察到 PlayerShot 与 DirectHit 事件，弹体完全清空后再进入受击；
   - 调整测试局部无敌时长为 1.40s（84 帧），使第二次 Windup -> Strike 结算时（约 69 帧）玩家仍处于无敌期，且在进入 Recover 后无敌时间结束（约 84 帧）；
   - 第二次挥击结算时独立核验距离 <= 72px、正面 120° 扇区、视线无遮挡，排除几何落空；
   - 验证攻击被无敌拒绝时 0 伤害、0 事件、arcCharge 未被清零；
   - 无敌结束时明确断言敌人仍处于同一次 Recover，此后仅观察至该次 Recover 结束（不混入下一轮攻击），全程采集事件核验无滞后补刀。
5. **跨波击杀测试真实致命前摇核验**：
   - 调整测试局部敌人生命为 10（单发致死）；
   - **修复波次切换前击杀断言**（`checkMultiWaveMeleeStateReset`）：废除累积标志 `verifiedInWindupImmediatelyBeforeLethalHit`，改为逐帧单步前置检查：在单步模拟前记录目标是否处于前摇且存活；仅当该步产生针对该目标的 `EntityDied` 致命事件时，断言该步前置状态必须为前摇；
   - 补齐对 `PresentationEventType::EnemyDied` 的真实断言（消除空代码块），并核验直击 `GameEventType::ProjectileHit`；
   - 捕获对应敌人 EntityDied 与第 1 波 WaveCompleted 事件；
   - 确认进入核心面板、候选合法后再选卡，推进至第 2 波，验证新敌人初始近战快照干净无残留。
6. **增强失败防护与消除警告**：
   - 新增 `findEnemyById` 辅助函数，全程步进前后锁定同一敌人 ID；
   - 所有目标查询失败均先通过 `neon_test::report` 记录失败，再安全退出；
   - 局部变量重命名消除可能引发的 `-Wshadow` 编译器告警。

#### 19.8.3 用户 Debug 定向测试实测记录与测试准备返工修正
用户在本地手动执行了 Debug 定向测试（代理未运行构建、测试或命令，未独立核实环境）：
- **构建结果**：重新构建退出码 0（编译修正 C3615 与 C4100 警告消除已生效）；
- **定向测试结果**：5 项肉鸽定向测试中 4 项通过、1 项失败，总耗时 6.57 秒，退出码 8：
  - `RogueliteCatalog`：通过；
  - `RogueliteProgression`：通过；
  - `RogueliteCombat`：通过；
  - `RogueliteIntegration`：通过；
  - `RogueliteEncounters`：耗时 3.86 秒，失败（退出码 8，2 处断言失败）：
    1. 原第 1436 行：`found valid LoS dodge scenario on real map`
    2. 原第 2505 行：`wave 1 cleared to open core panel`

两处测试准备失败归因（区分已核实的准备问题与推断）及已落盘返工方案：
1. **真实地图掩体视线遮断测试准备失败（原第 1436 行，归因与修正）**：
   - **已核实准备问题**：
     - 原搜索实现 `findLoSDodgeScenario` 仅遍历单一固定接近方向，并在检测到前摇后持续让玩家移动全部 21 帧直至挥击；
     - 玩家速度 240px/s，21 帧位移达 84px，而普通近战挥击触发与结算上限仅为 72px；持续移动 84px 导致在挥击帧玩家无论沿何方向均大幅脱离 72px 范围或脱离正面 120° 扇区，因此无法同时满足（距离 $\le 72$px + 正面扇区 + 障碍遮挡）的几何判定；
     - 原接近逻辑未覆盖两段式路径，且未在接近到达掩体拐角附近后停步等待前摇触发，存在在前摇前过早移动进入障碍阴影的假阴性；
   - **返工修正方案（已落盘）**：
     - 基于真实预设地图（BrokenDistrict、SplitCorridors、Crossfire）的实际障碍物拐角位置，设计两段式接近与短躲避路径候选（在实际测试通过前称其为“设计候选”）；
     - 接近阶段验证目标敌人保持在 `Pursuing` 状态；接近完成后停步并在开阔区域等待，严格捕获 `Pursuing -> Windup` 相邻帧相变，确保前摇开始前不提前进入遮挡；
     - 前摇开始后，执行可配置的短距离位移（4/6/8/10 步，位移 16–40px），随后停步保持（`movement={0,0}`）直至挥击结算；
     - 挥击瞬态严格捕获 `Windup -> Strike` 相邻帧相变，验证：距离 $\le 72$px、正面 120° 扇区（`dot >= 0.5f`）、视线被地图障碍物遮挡（`hasLineOfSight == false`）、0 伤害、0 伤害事件、0 表现事件；
     - 推进至收招 Recover 阶段后，沿闪避反方向逆向返回（`reverseDir`），在同一次 Recover 快照内证明重新恢复视线（`hasLineOfSight == true`）、仍处于 72px 内与正面扇区，且 0 滞后补刀；
     - 搜索设置 3000 次候选上限，超限时向 `std::cerr` 输出包含候选数、前摇触发数、超距/偏角/视线未遮挡/返回失败统计及最后几何状态的紧凑诊断日志；
     - 搜索与正式测试执行完全相同的输入序列（`approachSteps1`、`approachSteps2`、`waitSteps`、`dodgeMoveSteps`、`holdSteps`、`returnSteps`）。
2. **无敌期拒止测试第 1 波清波准备失败（原第 2505 行，归因与修正）**：
   - **已核实准备问题**：
     - 原第 1 波测试在开局后令玩家停留在初始出生点盲目向敌人远距离开火 300 步；
     - 在 Crossfire 地图中敌人随机生成在地图远端（500–800px），子弹飞行速度 600px/s 导致飞行耗时较长，且沿途存在横向障碍物阻隔，弹药打空后需等待 1.25s（75 步）换弹；在 300 步上限内未能稳定击中 5 发子弹击杀 50 生命的敌人，导致波次未完成、未打开核心升级面板而超时报错；
     - 此外原准备事件收集对 `EntityDied` 错误检查了 `ev.targetId`，未能与 `Simulation::settleEnemyDeath` 规范（`ev.sourceKind == GameEntityKind::Enemy && ev.sourceId == wave1EnemyId`）对齐；
   - **返工修正方案（已落盘）**：
     - 放弃远距离盲目开火，改为等待第 1 波 Chaser 追击靠近并进入前摇（距离 $\le 72$px，视线无遮挡）；
     - 在近距离贴身瞄准开火，按 `Simulation::settleEnemyDeath` 实际事件生成代码核验 `ev.sourceKind == GameEntityKind::Enemy && ev.sourceId == wave1EnemyId`；
     - 补齐真实 `PlayerShot`、目标 `ProjectileHit`、目标伤害、目标死亡与 `WaveCompleted` 的完整断言；任一必要准备条件失败先报告断言再安全退出，不继续执行后面的构筑与无敌窗口测量；
     - 若准备超时未达核心面板，向 `std::cerr` 输出包含游戏状态、当前波次、玩家生命/无敌、弹药/换弹、目标实体存活/生命/相位、玩家与敌人坐标、场上弹体数、射击与伤害事件计数的完整诊断快照；
     - 进入第 2 波后建立干净测量基准：等待第 1 波准备期间可能受击残留的无敌状态自然结束（`!player.invulnerable`），清理全部残留事件队列，重新记录 clean 的 initialHealth 基准；
     - 完整保留所有核心断言：动态选取 ArcLink、建立真实 arcCharge、非无敌受击清零、无敌受击保留且 0 伤害 0 事件、收招期间无滞后补刀。

- **当前数量口径明确区分**：
  - `RogueliteIntegration` 内部注册 **44 项**用例；
  - `RogueliteEncounters` 内部注册 **27 项**用例；
  - 当前完整 CTest 测试目标预期与实测均为 **59 项**（新增 `RogueliteEncounters` 独立可执行目标使 CTest 总数由 58 项增至 59 项；此前交付说明中的 58 项为笔误，已予以纠正；不改写历史批次确实为 58 项的验收记录）。

#### 19.8.4 用户最新两配置自动化验收实测数据（用户手动执行并提供）
用户在本地手动执行了最新的配置、构建与全量回归测试（代理未运行构建、测试或命令，未独立核实环境）：
- **CMake 重新配置**：退出码 0；
- **Debug 配置自动化验收实测数据**：
  - 完整构建退出码：0；
  - 编译器警告说明：最新 Debug 构建仍存在 C4127（常量条件表达式）警告，但构建成功（退出码 0）；明确不宣称已零警告，本轮不修改代码；
  - 五项肉鸽定向测试（`RogueliteCatalog`、`RogueliteProgression`、`RogueliteCombat`、`RogueliteIntegration`、`RogueliteEncounters`）：**5/5 全部通过**，总耗时 **2.30 秒**，退出码 0；
  - 完整 CTest 回归测试：**59/59 全部通过**，总耗时 **14.26 秒**，退出码 0。
- **Release 配置自动化验收实测数据**：
  - 完整构建退出码：0；
  - 五项肉鸽定向测试（5 项同上）：**5/5 全部通过**，总耗时 **1.07 秒**，退出码 0；
  - 完整 CTest 回归测试：**59/59 全部通过**，总耗时 **10.87 秒**，退出码 0。
- **回归执行环境说明**：
  - 完整回归按提供给用户的方案，在项目内 `out/build/x64-Publish/Testing/RogueliteTemp` 临时设置 `TEMP`/`TMP` 环境变量，并通过 `finally` 恢复；此为提供给用户的执行方案，不声称代理独立核实了环境。

#### 19.8.5 用户手动启动与初步试用反馈及范围限定
- **用户试用反馈**：
  - 用户在本地使用 Release 配置正常游戏入口启动：`NeonSiege.exe --roguelite-content-version=2`，试用后反馈“正常”。
- **限定人工反馈与完成范围**：
  - 只能记录为“新版启动及初步试用反馈正常”；
  - 不能宣称全部视觉、攻击躲避、碰撞边界及手感清单（第 8.4 节清单）已人工逐项验收；
  - 自动化通过结论严格限定于当前测试覆盖范围；
  - 默认启动仍为 Original 内容版本 1；Extended 内容版本 2 仍处于逐批开发中；
  - 本批仅包含内容版本基础、普通 Chaser 主动近战、只读快照与预警、回放格式 5 及显式试用入口；
  - 不得声明射手调整、增援、精英、Boss、10–15 分钟单局目标或整个新版关卡已完成。

#### 19.8.6 保留待办与后续批次规划
1. **第二批待办（已在第二批落盘实现）**：
   - 取消新版射手碰撞伤害与碰撞自毁；
   - 加强射击预警机制（0.60 秒长预警与视线遮挡重置）。
2. **长期待办保留项（均需后续实现与人工验收）**：
   - 增援系统；
   - 精英敌人与 Boss 机制；
   - 完整人工视觉、攻击躲避、碰撞边界与手感验收（第 8.4 节清单）；
   - 三核心与 12 张强化卡的综合平衡评估；
   - 10–15 分钟单局波次难度曲线与节奏调优；
   - 前摇/挥击/收招时长（0.35s/0.10s/0.70s）与 72 像素、120 度的手感搭配需用户在实际游戏中长期体验评估；
   - 回放仍不记录 `GameplayConfig` 的其余数值字段，此为既有架构限制，非本批引入。

### 19.9 操作确认

本轮仅在授权文件 `docs/roguelite_phase2_acceptance.md` 范围内登记最新用户验收数据与更新状态声明，**未运行构建、测试、游戏或任何 Git 命令**，
未联网，未修改任何生产代码、配置、CMakeLists.txt、旧测试或素材，未写 memory。

---

## 20. 新版肉鸽第二批实现登记：取消普通射手碰撞伤害与碰撞自毁＋加强射击预警

### 20.1 范围与边界

1. **版本隔离与契约保证**：
   - **严格门禁**：仅在 `ruleset == GameplayRuleset::Roguelite && rogueliteContentVersion == RogueliteContentVersion::Extended`（即新版肉鸽扩展内容）下生效；
   - **Legacy 规则集完全不受影响**：即使传入 `Extended`，Legacy 射手仍保留原有碰撞伤害与碰撞自毁，射击预警时长仍为 `config.shooterWarningDuration`（默认 0.30 秒）；
   - **原版肉鸽（Original，内容版本 1）完全不受影响**：射手仍保留原有碰撞伤害与碰撞自毁，射击预警时长仍为 `config.shooterWarningDuration`；
   - 不修改全局数值旋钮（`GameplayConfig` 默认值保持不变）；
   - 不修改第一批近战攻击系统、回放格式 5 协议、卡片池、关卡波次或增援/精英/Boss。

2. **核心业务行为**：
   - **取消普通射手碰撞伤害与自毁**：
     - 在扩展肉鸽下，当玩家与普通射手碰撞判定重叠时，射手不再对玩家施加接触碰撞伤害（玩家生命值不受损失），射手自身不执行 `defeat()` 自毁，亦不推挤/弹开玩家；
     - 接触不产生任何非玩家受击打断（不触发 `recordBreak()`，不重置电弧充能与专注连击层数）；
     - 射手仍保留其远程投射物攻击与伤害，子弹命中玩家正常扣血并打断构筑层数；
     - 近身接触时，射手继续维持自身射击决策与冷却循环（可正常前摇、开火与开火冷却，不会异常卡死或崩溃）。（返工更正：射手没有换弹，原文“换弹冷却”改为“开火冷却”。）
   - **加强射击预警机制**：
     - 新版射手预警时长统一使用 `ShooterAttackTuning::extendedWarningDuration = 0.60f`（60Hz 下 36 帧），替代原版 0.30 秒；
     - 射手在蓄力准备射击时进入预警状态（`warningActive == true`，`warningProgress` 从 0.0f 匀速增至 1.0f）；
     - **掩体视线遮挡重置**：若在预警期间玩家利用地图障碍物阻隔视线（`!hasLineOfSight`），射手预警立即中断并重置（`warningActive` 变为 false，`warningProgress` 归零）；当玩家重回视线后，预警从 0 重新完整计时 0.60 秒后方可开火；
     - **暂停与死亡清理**：游戏暂停时预警进度与开火冷却严格冻结；射手在预警期间被击杀时，预警状态与瞬态呈现完全清除，发出 `EntityDied` 事件。
   - **呈现与渲染层接入**：
     - `SdlGameRenderer.cpp` 中新增 `drawShooterWarningRing`，在射手处于预警蓄力期间绘制预警环：环半径固定（射手半宽 + 6 像素），变化的是按 `warningProgress` 增长的进度弧以及随进度升高的亮度与不透明度；（返工更正：原文“动态扩散收缩”与实现不符，经只读核对源码后更正。）
     - 纯栈内存数组，零堆分配；严格保存并恢复 SDL 渲染器混合模式与绘制颜色。

### 20.2 代码改动清单（已全部落盘）

1. `src/core/Enemy.h`：
   - 增加 `struct ShooterAttackTuning { static constexpr float extendedWarningDuration = 0.60f; };`。
2. `src/core/WaveManager.h`：
   - 在 `spawnNextWave()` 敌人实例化逻辑中，对 `EnemyKind::Shooter` 使用 `rogueliteContentVersionIsExtended(config.ruleset, config.rogueliteContentVersion) ? ShooterAttackTuning::extendedWarningDuration : config.shooterWarningDuration`。
3. `src/core/Simulation.h`：
   - 声明只读辅助成员函数 `bool ignoresShooterContact(const Enemy& enemy) const noexcept;`。
4. `src/core/Simulation.cpp`：
   - 实现 `ignoresShooterContact`：判定 `usesExtendedRogueliteContent() && enemy.kind() == EnemyKind::Shooter`；
   - 在 `Simulation::step()` 碰撞循环中，增加 `else if (ignoresShooterContact(enemy))` 旁路分支，跳过接触伤害与 `defeat()` 结算。
5. `src/core/GameSnapshot.h`：
   - 复用既有 `EnemySnapshot` 中的 `warningActive` 与 `warningProgress` 字段，无需增加字段或更改布局。
6. `src/sdl/SdlGameRenderer.cpp`：
   - 增加 `drawShooterWarningRing` 闭包与绘制调用，门禁限定仅在扩展肉鸽且射手预警激活且存活时渲染。
7. `exercises/commercial_roguelite_encounters.cpp`：
   - 首版（Antigravity）：`RunConfig` 与 `makeConfig` 扩展支持 `shooterHealth`、`shooterWarningDuration`、`shooterFireInterval`、`maximumEnemyProjectiles`、`playerInvulnerabilityDuration`、`enemyProjectileDamage`、`enemyContactDamage`；增加 `directionTo`、`computeHitbox`、`findFirstShooter`、`advanceToWave2Shooter` 辅助函数；新增 11 项射手用例。该首版从未构建，静态审查发现编译接口错误与证据缺口，已按 20.5 节整体返工；
   - 返工版（Claude）：见 20.5 节，现注册射手用例 15 项。
8. `docs/roguelite_phase2_acceptance.md`：
   - 登记第二批设计、范围、测试覆盖及状态。

### 20.3 测试覆盖与数量口径说明

> 本节已按 20.5 节返工结果重写。首版 11 项用例的名单保留在 20.5.1 的问题记录中，供历史对照。

1. **`commercial_roguelite_encounters.cpp` 第二批射手用例（返工后 15 项；2026-10-06 定向修正后 16 项，见 20.6）**：
   - `checkShooterVersionIsolation`：Legacy（请求 Extended）、原版肉鸽、新版肉鸽三种组合，弹体上限显式为 0；Legacy/原版以“射手死亡那一步自身的事件”为证（EntityDied、EnemyDied 表现、来源为该射手且数值为 10 的接触伤害事件与表现、血量精确 −10、无得分、射手消失），新版逐步审计 10 个真实重叠快照无伤害、无死亡、无事件；
   - `checkExtendedShooterContactDealsNoDamage`：新版接触逐步审计 30 个真实重叠快照（相邻快照持续重叠），无玩家伤害事件/表现、无射手死亡、无得分、无敌方射击与弹体、血量与射手生命不变、电弧充能不变；
   - `checkExtendedShooterContactDoesNotPushThePlayer`：接触与“不推挤”分开证明：①零输入且前后快照均重叠的每一步，玩家包围盒逐位不变；②重叠状态下沿不受墙体/障碍影响的方向移动，每步实际位移精确等于指令位移；
   - `checkShooterContactDoesNotBreakArcCharge`：动态合法选择 ArcLink 并核验其已启用，真实命中射手获得电弧充能后与射手持续接触 30 个重叠快照，充能保持；
   - `checkShooterProjectileDealsExactDamageAndBreaksBuild` (revised in 20.6): damage set to 15. Each measured episode starts from a snapshot with no enemy and no player projectile in flight, the player not invulnerable and arc charge > 0. The first EnemyShot after that start must be fully verified; that bullet is then the only enemy projectile, and the first hit on the player names it by projectile id. A second shot before the hit, a miss, or a hit that can no longer be judged abandons the episode and a new one starts (at most 12). For the attributed hit: one ProjectileHit from that bullet (target player, value 15), one DamageApplied from that bullet (15) and no other player damage, one PlayerDamaged and one ProjectileHit presentation from that bullet, health exactly −15, arc charge cleared from a positive value, invulnerability started. Health loss alone is never taken as a hit.
   - `checkInvulnerableShooterHitDoesNotBreakBuild`：无敌时长 4 秒；无敌期间命中仍产生 ProjectileHit，但无 DamageApplied、无 PlayerDamaged 表现、血量不变、电弧充能不变；
   - `checkInvulnerableShooterContactIsHarmless` (new in 20.6): invulnerability (4 s) is earned through a real bullet hit (damage event, invulnerable after, health exactly −10). The player then walks into the living Extended shooter; at least 10 post-step snapshots must show the hitboxes overlapping while the player is still invulnerable. Across that window: the shooter does not self-destruct, no DamageApplied with an Enemy source (body contact), no EntityDied or EnemyDied presentation for the shooter, score unchanged, shooter health unchanged, and no player damage event, PlayerDamaged presentation or health change at all (refused bullet hits, which carry a Projectile source, are allowed but must not harm). The window ends as soon as a post-step snapshot no longer shows invulnerability.
   - `checkExtendedShooterWarningDurationIsSixtyHundredths`：核对编写常量为 0.60 秒；默认配置（0.30）与自定义配置（0.45）下新版射手均为完整 36 步预警并以已核验射击结束；
   - `checkOriginalShooterKeepsConfiguredWarningDuration`：原版默认 0.30 秒（18 步）、原版自定义 0.45 秒（27 步）、Legacy（请求 Extended）自定义 0.45 秒（27 步）；
   - `checkShooterWarningCancelledByObstacleAndRestartsFully`：SplitCorridors 地图，玩家真实移动到障碍后：取消步预警由开变关、独立视线判定为“阻断”、进度归零且无射击；阻断期间预警保持关闭；恢复视线的重启步进度为一步份额（从零开始）；重启至射击满 36 步；
   - `checkShooterCloseRangeFireAndCooldown` (damage attribution revised in 20.6): the player closes to ≤ 40 px and keeps following; the first and second shots both leave from ≤ 60 px at the firing step, each after a full 36-step warning; the cooldown between them is a full 1.2 s window; the shooter's body never deals damage. At least one close-range bullet must deal damage that is attributed to a verified shot: either the immediate same-step hit verified by `examineShooterShot` (matched by its projectile id), or the single hit that resolves the first shot's bullet while it is the only enemy projectile in flight and no new shot has been fired.
   - `checkShooterFullProjectilePoolSkipsShotButRestartsCooldown`：弹体上限 1、敌弹速度 1 像素/秒保持池满：满池时预警照常跑满 36 步但不射击、无射击事件与表现、在轨弹体仍为 1；被跳过的射击仍启动完整冷却；慢速弹 5 秒寿命结束、池空后再次产生已核验射击；
   - `checkShooterPauseFreezesWarningAndCooldown`：经 `InputCommand.pausePressed` 真实暂停与恢复（核验 GameStateChanged 与状态）；预警中段与冷却中段各暂停 45 步，期间射手位置、预警状态与进度、玩家、在轨弹体位置、得分均逐步不变且无任何事件；恢复后暂停前后合计的预警步数与冷却步数仍为完整 36 步与 1.2 秒窗口，在轨弹体恢复移动；
   - `checkShooterDeathDuringWarningSettlesOnce`：致死步的前一帧快照处于预警（进度 > 0）；致死步 EntityDied 一次、EnemyDied 表现一次（含 100 分）、得分精确 +100、无射击；同步 WaveCompleted(2)、在轨弹体清空、进入 Victory；其后 60 步无二次结算；
   - `checkShooterStateClearedAcrossWavesAndReset`：第 2 波射手在预警中被击杀 → 强化面板（弹体已清空）→ 动态合法选择强化卡 → 第 3 波新射手为新实体、初始无预警且进度为 0，首个预警完整 36 步；第 3 波预警进行中执行 `reset` → 回到第 1 波、无射手、无弹体、得分清零、无残留射击事件，再次进入第 2 波后射手预警仍完整 36 步；
   - `checkVersionFiveRoundTripsShooterBehaviour`：Extended 与 Original 两盘格式 5 回放带写出再读回，用读回的规则集、内容版本、地图与种子分别构建接触运行与预警运行：Extended 接触无害、预警 36 步；Original 接触同帧致死、预警 18 步。

2. **数量口径核对**：
   - `RogueliteIntegration` 内部用例：**44 项**（未改动）；
   - `RogueliteEncounters` internal cases: **43** (stage-1 27 kept unchanged + stage-2 shooter cases 16, after the 20.6 correction added `checkInvulnerableShooterContactIsHarmless`). The earlier counts of 38 (first draft) and 42 (first rework) are superseded;
   - 完整 CTest 测试目标：未新增目标，预期仍为 **59 项**；内部用例数量不等于 CTest 目标数量；
   - 历史批次 58 项 CTest 目标记录保留原样，未作改写。

### 20.4 当前状态与操作确认

- **Current status: Stage 2 passed owner-run Debug and Release targeted and full regression acceptance. The version-2 shooter manual trial was completed with no issues reported.** See 20.7 for the owner-run results and the accepted scope.
- **Earlier status (historical, superseded by 20.7):** "Saved; not yet rebuilt or tested in the user's MSVC environment." This applied to the stage-2 production code and the test revision after the 20.6 correction, before the owner-run acceptance. Stage-1 build and test results were never used as stage-2 evidence.
- **首版登记的历史表述**：首版本节曾写明“未运行构建、测试、游戏、Git、安装或联网操作”。首版测试实际含编译接口错误（见 20.5.1），从未构建，此记录保留。
- **待办保留**：第三批及后续规划（增援系统、精英/Boss、数值平衡及 10–15 分钟单局波次调优）保持待办，不顺手实现。

### 20.5 第二批测试静态返工记录（Claude 接手，2026-10-06）

授权范围：仅修改 `exercises/commercial_roguelite_encounters.cpp` 与本文档；生产代码、`roguelite_test_support.h`、`CMakeLists.txt`、`RogueliteIntegration` 均未改动。

#### 20.5.1 首版存在的问题（只读核对确认）

1. 编译接口错误（云端 g++ 编译复现，共 4 处）：
   - `neon::canOccupy(testBounds, sim.snapshot().worldBounds, &obstacles)`：不存在公共 `neon::canOccupy`（仅为 `Enemy` 私有成员），`GameSnapshot` 无 `worldBounds`；
   - `sim.setPaused(true/false)` 两处：`Simulation` 无 `setPaused`。
2. 显式 0 弹体上限失效：`RunConfig.maximumEnemyProjectiles` 默认 0 且仅 `> 0` 时覆盖，“隔离接触”的 0 实际仍为 64。
3. 准备流程不严密：选核找不到时回退索引 0；未核验 CoreSelected、所选核心与其加成启用；清追击者、等弹体、等无敌超时后仍返回成功；调用点仅 `CHECK_TRUE` 后继续使用无效目标。
4. 预警与开火混淆：多处以 `warningActive` 变 false 视为开火；计时可能从准备阶段残留的预警中途开始；重启预警以“至少 30 步”代替完整 0.60 秒。
5. 证据缺口：接触测试未真正隔离弹体；零输入 60 帧被当成持续重叠；Legacy/Original 接触死亡只看下一帧；血量下降被当成子弹命中；无敌拒绝、近身开火帧距离、冷却全周期、满池、暂停中的弹体与冷却、致死前一帧预警、跨波与 reset、回放后实际行为、原版自定义预警等均未覆盖或证据不足。

首版 11 项用例名单（历史）：`checkShooterVersionIsolation`、`checkExtendedShooterContactDealsNoDamageAndDoesNotPush`、`checkShooterContactDoesNotBreakArcCharge`、`checkShooterProjectileDealsDamageAndBreaksBuild`、`checkExtendedShooterWarningDurationIsSixtyHundredths`、`checkOriginalShooterKeepsConfiguredWarningDuration`、`checkShooterWarningCancelledByObstacleAndRestartsFully`、`checkShooterCloseRangeFireAndCooldown`、`checkShooterPauseFreezesWarningAndCooldown`、`checkShooterDeathDuringWarningCleansState`、`checkVersionFiveRoundTripsShooterBehaviour`。

#### 20.5.2 返工内容

1. **配置**：`maximumEnemyProjectiles` 默认哨兵 −1，`>= 0`（含显式 0）即覆盖；第一批 27 项未设置该字段，行为不变。新增 `playerInitialHealth`、`enemyProjectileSpeed`（≤0 不覆盖）。射手用例统一使用 1000 生命，避免长观察中途 Gameover；所有伤害结论均为单步精确差值。
2. **准备流程** `prepareWave2Shooter`：第 1 波以 `WaveCompleted(1)` 为完成证据；肉鸽必须出现核心面板，按卡面查找目标核心（找不到即失败，无回退），核验 CoreSelected（值与面板位置）、`selectedCore` 与对应加成启用；Legacy 不得出现面板；第 2 波必须恰有 1 名射手；清理追击者时一次只允许一发子弹在空中、仅射击 150 像素内的追击者、射线（含延长线）不得擦过射手；最后等待无敌结束且无玩家子弹在空中。任一环节失败返回原因，调用点经 `setupIsUsable` 报告后立即退出。
3. **独立几何**：视线用测试内双精度线段裁剪判定，障碍外扩/内缩 0.5 像素区分“通畅/阻断/模糊”，模糊不作证据；重叠用测试内开区间矩形判定；未使用生产 `hasLineOfSight`/`intersects`/`canOccupy` 作为期望来源。
4. **射击证据** `examineShooterShot`：同一步恰好一个来自该射手的 EnemyShot 游戏事件与一个 EnemyShot 表现事件，位置一致且等于射手中心；并存在一枚敌方弹体，方向等于射手中心指向同步玩家中心、左上角恰好位于一步飞行距离处；或该步弹体已命中玩家（ProjectileHit）。 (Superseded by 20.6: the same-step hit is now accepted only under strict association conditions.)
5. **计时**：只从同一射手相邻快照 false→true 的那一步开始计数，到结束步（含）为止；判定窗口为理想步数或多 1 步（float32 倒计时量化），并核验起始进度等于一步份额、进度单调上升、全程视线未阻断、预警期间无射击。
6. **规划序列**：障碍与“预警中击杀”两类用例先在 `Simulation` 的普通副本上搜索输入序列，再在正式运行上逐条重放同一序列并逐阶段断言；未增加任何生产测试后门。
7. **移动**：追逐使用测试内 16 像素网格广度优先绕障，避免贴墙卡死。

#### 20.5.3 静态检查与云端参考结果（不替代用户 MSVC 验收）

经用户同意，在 Claude 的隔离云端沙箱（Linux，g++，C++17）中编译 `neon_core` 所需源文件与本测试并运行，结论仅作参考：

- 首版测试：4 处编译错误，与 20.5.1 一致；
- 返工后：`-Wall -Wextra -Wshadow -Wconversion -Wunused-const-variable=2` 下测试文件零警告；`-O2` 与 `-O0 -D_GLIBCXX_DEBUG` 运行均 `PASSED (0 failure(s))`；AddressSanitizer/UBSan 运行无报告；
- 稳健性：将种子换为 650 组其他值重跑，第二批 15 项用例零失败（用于模拟不同标准库随机分布造成的出生点差异）；同一扫描中第一批部分用例（如 “legacy chaser survives the wait”“build stack (arc charge) established before hit”）在其他种子下失败，固定种子下通过，本轮未改动第一批；
- 变异检查：对生产代码临时注入 12 类缺陷（取消接触门禁、新版误用配置预警、原版误用 0.60 预警、视线不重置、无冷却、忽略弹体上限、不打断构筑、缺失射击表现、瞄准偏移、暂停时弹体移动、接触推挤、接触静默致死等），每类均被第二批用例检出；注入仅在云端副本进行。

以上不是 MSVC 构建通过、定向测试通过、完整回归通过或人工试玩结论。

> Attribution note (added with 20.6): every result in this subsection was produced by Claude in its own cloud sandbox for the first rework revision (42 internal cases). It is reference evidence reported by Claude, not independently verified locally. It does not apply to the corrected revision described in 20.6, which has not been compiled or run anywhere.

#### 20.5.4 未覆盖与风险

1. 射手与玩家中心完全重合时“安全跳过零方向发射”无法经公开输入稳定复现，未覆盖。
2. 生产代码现状：敌弹造成玩家伤害的 `DamageApplied` 事件只设置 `targetKind`（被赋值两次），未设置 `targetId`；测试改以来源弹体 id 匹配。本批未改生产代码，供 Codex 审查判断是否另行处理。
3. MSVC `/W4` 下的新警告、MSVC 与 libstdc++ 随机分布差异导致的场景差异，只能由用户构建与运行确认。
4. 弹体速度、玩家速度等在测试中按当前默认配置推导；若后续调整默认值，相关精确断言需同步。

#### 20.5.5 操作确认

本轮未在用户电脑上运行构建、测试、游戏、Git、安装或联网操作，未写 memory，未改生产代码、支持头文件、`CMakeLists.txt` 或其他测试。等待用户手动验收：Debug 构建 → Debug 定向 → Debug 完整回归 → Release 构建 → Release 定向 → Release 完整回归 → 版本 2 人工试玩。

### 20.6 Focused stage-2 test correction (Claude, 2026-10-06, after Codex review)

Scope: only `exercises/commercial_roguelite_encounters.cpp` and section 20 of this document. The 27 stage-1 cases and their assertions, production code, `roguelite_test_support.h`, `CMakeLists.txt`, `RogueliteIntegration` and all other tests are unchanged.

#### 20.6.1 Shot evidence: stale-projectile ambiguity removed (`examineShooterShot`)

- The game-event, presentation-event, position, direction and in-flight projectile checks are unchanged. A matching in-flight projectile still verifies the shot on its own.
- The immediate-hit fallback (the new bullet struck the player within the firing step and so never appears in a snapshot) is now accepted only when all of the following hold: no enemy projectile was in flight in the before-step snapshot, the step holds exactly one enemy-projectile hit on the player, and no enemy projectile is left in the after-step snapshot. Only then can the hit come from nothing but the new bullet. The hit's projectile id is recorded as `hitSourceId`.
- Any other same-step hit makes the evidence `ambiguous`: the shot is not verified and a detail message names the counts. No production API was added and no same-step hit is assumed to be the new bullet.
- `followCleanWarning` skips a warning whose shot evidence is ambiguous, in the same way it skips a warning broken by sight, so measured warnings always end in an attributable shot.

#### 20.6.2 Damaging hit tied to the observed firing episode (`checkShooterProjectileDealsExactDamageAndBreaksBuild`)

- The historical `verifiedShotSeen` flag is gone. Attribution now comes from controlling the scenario (see 20.3): an episode starts only with no enemy and no player projectile in flight, the player not invulnerable and the build charged. The measured shot is the first one after that start, and no further shot is allowed before its bullet resolves. The damaging hit is that bullet's hit, identified by projectile id, and DamageApplied and the presentations are matched by that id.
- Ambiguous or unjudgeable episodes are abandoned and retried. There is no fallback to "health decreased".
- The exact damage, health delta, presentation events, invulnerability activation and arc-charge clearing assertions are retained.

#### 20.6.3 Related attribution tightening (`checkShooterCloseRangeFireAndCooldown`)

- The close-range damage claim no longer counts every projectile DamageApplied in the window. It credits only damage tied to a verified close-range shot, as described in 20.3. This follows directly from 20.6.1, because the same-step fallback now records the projectile id.

#### 20.6.4 Invulnerable body-contact coverage (new case `checkInvulnerableShooterContactIsHarmless`)

- Registered in `runAll()` directly after `checkInvulnerableShooterHitDoesNotBreakBuild`. Invulnerability comes from a real bullet hit after setup has finished. The setup helper's wait for invulnerability to expire happens before that hit and is not relied on for this case. Body-contact events (DamageApplied with an Enemy source, shooter EntityDied/EnemyDied) are told apart from projectile hits (Projectile source). Details are in 20.3.

#### 20.6.5 Counts

- `RogueliteEncounters` internal cases: 27 + 16 = **43**.
- `RogueliteIntegration`: 44, unchanged.
- No new CTest target; the full CTest target count remains **59**.

#### 20.6.6 Verification status of this revision (at the time of the correction; superseded by 20.7)

- At the time: Saved; not yet rebuilt or tested in the user's MSVC environment.
- As instructed, nothing was compiled or run for this correction, not even in Claude's cloud sandbox. The only checks were static: reading the code, a bracket-balance count, and confirming that the functions and fields used exist in the current headers. The cloud results in 20.5.3 belong to the previous revision and are not extrapolated to this one.

#### 20.6.7 Remaining limitations

1. The episode-based damage case and the close-range attribution depend on enough clean episodes occurring within their step budgets (at most 12 episodes, or the cooldown window, respectively). If the MSVC run cannot find one, the case reports a failure; it never passes silently.
2. When the immediate-hit fallback is ambiguous, a warning is skipped by `followCleanWarning`. A shot observed through `followWarningFrom` directly (the close-range second shot, the pause case, the full-pool stage 4) reports ambiguity as a failure rather than retrying.
3. The coincident-centre zero-direction skip remains uncovered. The DamageApplied missing `targetId` (production) and possible MSVC `/W4` warnings remain as listed in 20.5.4.

#### 20.6.8 Operations not performed

No build, test, game, Git, installation or network operation was run, either on the user's computer or in the cloud sandbox, and no memory was written. Acceptance order for the user: Debug build → Debug targeted → Debug full regression → Release build → Release targeted → Release full regression → version-2 manual play test.

### 20.7 Final stage-2 acceptance (owner-run, 2026-10-06)

All results in this section were supplied by the owner. They were not executed by Claude or Codex, and the agents did not independently verify the environment.

#### 20.7.1 Automated acceptance

| Configuration | Build exit code | Targeted (5 Roguelite tests) | Targeted time / exit | Full CTest | Full time / exit |
|---|---|---|---|---|---|
| Debug | 0 | 5/5 passed | 3.31 s / 0 | 59/59 passed | 14.58 s / 0 |
| Release | 0 | 5/5 passed | 1.15 s / 0 | 59/59 passed | 11.88 s / 0 |

- Targeted tests: `RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`.
- No new CMake reconfiguration result was supplied for this round. The latest builds are not claimed to be warning-free.
- The full regressions used the supplied owner-run procedure: `TEMP`/`TMP` were temporarily set to `out/build/x64-Publish/Testing/RogueliteTemp` and the original variables were restored in `finally`. This is the supplied procedure, not an environment independently verified by the agents.
- These timings are stage-2 results. The stage-1 results (Debug 2.30 s / 14.26 s, Release 1.07 s / 10.87 s, in the stage-1 summary and section 19) are separate and unchanged.

#### 20.7.2 Manual trial

- Entry: the normal Release entry `NeonSiege.exe --roguelite-content-version=2`.
- Record: Version-2 shooter manual trial completed; the owner reported no issues.
- The owner confirmed this feedback refers specifically to Neon Siege's version-2 shooter trial. It is not extrapolated to exhaustive verification of every geometry, timing boundary, visual condition, balance scenario, or the full game.

#### 20.7.3 Acceptance statement and scope

Stage 2 passed owner-run Debug and Release targeted and full regression acceptance. The version-2 shooter manual trial was completed with no issues reported.

The accepted scope is limited to:
- Extended-only removal of ordinary shooter body-contact damage and contact self-destruction;
- preservation of genuine enemy-projectile damage;
- the 0.60-second Extended warning and the warning-ring presentation;
- warning cancellation and restart, cooldown, pause, cleanup, content-version isolation, and the scenarios covered by the current tests.

Default startup remains Original content version 1. Extended content version 2 remains under staged development.

#### 20.7.4 Counts

- `RogueliteEncounters`: 43 internal cases (27 stage-1 + 16 stage-2).
- `RogueliteIntegration`: 44 internal cases.
- Full CTest: 59 targets. Historical 58-target records remain historical.

#### 20.7.5 History retained

- First-draft static blockers (20.5.1): four compile-interface errors found by static review and reproduced only in Claude's cloud sandbox. They were never observed as owner-run local build failures.
- Test rework (20.5) and the focused attribution correction (20.6) are kept as recorded.
- The cloud reference results in 20.5.3 belong to the first rework revision and remain distinct from this final local acceptance.
- Save/synchronization correction: after the 20.6 correction, Claude's first save to the local project wrote the previous revision; Codex detected this. The corrected files were re-saved and verified by reading them back (test file 273,063 bytes, SHA-256 `6c4ee3045984f8054a222d01a5ae778886137f5f4d955a3dbb62a89a2d74951e`) before the owner ran this acceptance.

#### 20.7.6 Outstanding

- Coincident-centre zero-direction skipping is not covered.
- The existing production enemy-projectile `DamageApplied` event lacks `targetId`; this batch did not fix that production issue.
- Reinforcements, elites, Boss encounters, comprehensive balance, and the 10–15-minute per-run objective remain unfinished. Stage 3 has not been started.

#### 20.7.7 Operations for this documentation update

Only this document was modified (the top-level status summary and section 20). No code, configuration, `CMakeLists.txt`, tests or assets were changed. No build, test, game, Git, installation, network or memory-write operation was performed by the agent.

---

## 21. Stage 3: bounded reinforcements (Extended content only)

**Status: Stage 3 passed owner-run Debug and Release targeted and full regression acceptance; the version-2 stage-3 manual trial received positive owner feedback. See 21.12.**

*Historical status (superseded by 21.12):* "see 21.11 (owner-run Debug build and targeted tests on the 21.10 revision; test-only correction saved, not yet rebuilt or retested)." Subsections 21.1–21.9 describe the first saved revision; 21.10 records the focused correction that supersedes the affected statements; 21.11 records the first owner-run results and the follow-up test correction; 21.12 records the final owner-run acceptance. Apart from the owner-run results quoted in 21.11 and 21.12, the subsections describe saved code and static review as it stood when each was written.

### 21.1 Approved decisions (owner, 2026-10-06)

- D1: reinforcements begin at wave 4; waves 1–3 are unchanged.
- D2: only table B is implemented (planned total 96). Table A (118) is not implemented; it remains a documented alternative only.
- D3: reinforcement members are ordinary Chasers only; the initial enemy composition is unchanged, so the living-shooter ceiling stays 3 and `maximumEnemyProjectiles` stays 64.
- D4: separate test executable `CommercialRogueliteReinforcements`, CTest name `RogueliteReinforcements`. `ReinforcementSpawned` and `ReinforcementForfeited` are appended to `GameEventType`; no existing value is renumbered and no `PresentationEventType` was added.
- D5: shared production profile `makeProductionGameplayConfig`; Extended production `maximumEnemiesPerWave = 16`; a truncated final group may be partial.
- D6: transparent forfeiture with explicitly degraded completion. The run-fault / Gameover alternative is not implemented.
- Default startup remains Original content version 1; Extended content version 2 is still selected with `--roguelite-content-version=2`.

### 21.2 Table B as implemented

| Wave | Initial | Groups (Chasers) | Total | Living cap | Count threshold | Deadline |
|---|---|---|---|---|---|---|
| 1–3 | 3, 4, 5 | none | 3, 4, 5 | — | — | — |
| 4 | 6 | [2] | 8 | 8 | 3 | 8 s |
| 5 | 7 | [3] | 10 | 9 | 3 | 8 s |
| 6 | 8 | [3] | 11 | 10 | 4 | 8 s |
| 7 | 9 | [3] | 12 | 11 | 4 | 7 s |
| 8 | 10 | [3] | 13 | 12 | 5 | 7 s |
| 9 | 11 | [3] | 14 | 13 | 5 | 7 s |
| 10 | 12 | [2, 2] | 16 | 14 | 6 | 6 s |

Initial 75 + reinforcements 21 = 96 (+28%). Warning 1.0 s per member; minimum gap 2.0 s between groups of one wave.

### 21.3 Files and integration

New:
- `src/core/RogueliteReinforcementSystem.h/.cpp`: table B, `planReinforcementWave`, member keys, and the scheduler class `RogueliteReinforcementSystem` (`resetRun`, `beginWave`, `update`, `closeWave`, `abandonWave`, `hasOutstanding`, `fillSnapshot`).
- `src/core/GameplayProfile.h/.cpp`: `makeProductionGameplayConfig` and `ExtendedContentProductionProfile::maximumEnemiesPerWave = 16`.
- `exercises/commercial_roguelite_reinforcements.cpp`: the new test target.

Modified:
- `src/core/Simulation.h/.cpp`: owns `reinforcementSystem_`; `reset` calls `resetRun(runSeed_)`; `startNextWave` calls `beginWave` with the wave's initial enemies; the Playing path calls `updateReinforcements` after dead-enemy removal and before the completion check, and a step that entered Gameover calls `abandonWave`; completion additionally requires `!hasOutstanding()` and calls `closeWave()` before any transition; `spawnReinforcement` and `recordReinforcementForfeit` record the new events; `snapshot` fills `reinforcements`. Every call is gated by `usesExtendedRogueliteContent()`.
- `src/core/WaveManager.h`: `plannedInitialEnemyCount` and `enemySpeedForSpawnIndex` expose the existing formulas; `spawnNextWave` uses them with unchanged behaviour and unchanged random consumption.
- `src/core/GameSnapshot.h`: `ReinforcementMarkerSnapshot`, `ReinforcementSnapshot`, and `GameSnapshot::reinforcements` (neutral defaults).
- `src/core/GameEvent.h`: the two appended event types and their documented payloads.
- `src/sdl/SdlGameRenderer.cpp`: warning markers, HUD line, degraded intermission and Victory text, using existing SDL drawing and text only.
- `src/GameApplication.cpp`: builds its config from the profile.
- `CMakeLists.txt`: new core sources, the new executable and `add_test(NAME RogueliteReinforcements ...)`.
- `src/core/RogueliteContentVersion.h`: comments only.

Not modified: `ReplayTape.*`, `PresentationEvent.h`, audio and effects, `GameplayConfig` defaults, `main.cpp`, existing tests, `roguelite_test_support.h`, cores and cards.

### 21.4 Configuration, profile and replay boundaries

- Legacy (including a Legacy request for Extended) and Roguelite/Original profiles equal today's configuration; `GameplayConfig` defaults are unchanged (`maximumEnemiesPerWave` stays 12).
- `maximumEnemiesPerWave` stays the maximum actually spawned per wave, reinforcements included: `I = max(0, min(wave + 2, M))`, `R = max(0, min(T, M) − I)`, allocated to groups in order, last group may be partial, empty groups omitted, no backfill of failed initial spawns. Planned totals: M = 16 → 96; M = 12 → 89; M = 0, 1, 3, 6 → no reinforcements.
- No heuristic touches an explicit value; an explicit 12 under Extended is honoured as 12.
- Canonical production-profile replay: a format-5 tape's ruleset and content version select the profile; seed, map and fixed step come from the tape. Replay format 5 is unchanged. Arbitrary custom-config replay is not covered and was never serialized.
- Extended content version 2 is still a development version. Older version-2 tapes recorded before this change may replay differently, because waves 4–10 now contain reinforcements and the production limit is 16. After content release, such changes require a new content version.
- The scheduler has its own `std::mt19937`, seeded from the run seed with its own `seed_seq` constants, reseeded only by `resetRun`. Legacy and Original never call the scheduler, so they consume no extra draws and no extra entity ids. Entity ids are taken from `nextEntityId_` only for enemies actually inserted.

### 21.5 Lifecycle, counts and bounded failure

- One group active at a time. Eligibility: living ≤ threshold or deadline (later groups also need the 2.0 s gap), or living = 0 (skips gap and deadline). Eligibility never bypasses capacity: activation requires living + group size ≤ living cap and reserves all of the group's slots at once. The deadline and gap of later groups count from the previous group's complete resolution; the first group's deadline counts from wave start.
- Members resolve individually: Placing → Warning (full 1.0 s marker) → Spawned, or Forfeited. A member keeps its slot while relocating or re-warning; the slot is freed only on spawn or forfeit. The next group cannot activate until the active group has fully resolved.
- Counts per wave: queued + placing + warning + spawned + forfeited == budget; reserved == placing + warning; living + reserved ≤ living cap; spawned is cumulative. A wave completes only when living == 0 and queued + placing + warning == 0; `WaveStarted`/`WaveCompleted` stay once per wave.
- Placement: own-engine random search with the existing safety rules, then deterministic candidates (the wave's initial positions, then a 16 px grid) ordered farthest from the player first with a stable tie order. World bounds, obstacles, the player safety margin, living enemies and other active warnings are never bypassed. A failed search means "not found".
- Released enemies are appended after the enemy update loop of the step, so they cannot move, attack or deal damage until the next step. They are ordinary Chasers with the existing health scaling, speed formula (spawn index = planned initial + member ordinal), size and damage.
- Per-member cumulative allowances: at most 5 placement passes, at least 0.5 active seconds apart; at most 3 warnings including the first. Counters never reset between Placing and Warning. A member that needs another pass or warning after its allowance is spent is forfeited at once (this covers the fifth-pass-success-then-invalid case without deadlock). A hard active-time bound of 307/60 s per group, from activation, forfeits anything still unresolved; it advances only on genuine Playing steps and uses the actual step length for other step sizes. A shortened warning never spawns. (Corrected in 21.10: the first revision let a warning that completed on an update crossing the bound still spawn; the bound now takes precedence.)
- Static observation: with these allowances the longest natural sequence at 60 Hz ends 240 steps (4.0 s) after activation, so at 60 Hz the 307-step bound is a backstop; it becomes the deciding limit only with longer steps (covered by a 0.9 s-step module case).
- Each forfeit releases its slot once, increments the wave-local and run-wide loss counts once and records `ReinforcementForfeited` once, with no entity id, no score and no death or damage presentation.
- Gameover drops pending groups and markers without counting them as forfeits. Reset, restart, a new run and a map change reset everything.

### 21.6 Persistent degraded-completion reporting

- Run-wide `runForfeited` and `runDegraded` survive every wave boundary and terminal state; they are cleared only by reset, restart, a new run or a map change. Wave-local counts are replaced when the next wave begins.
- HUD (Extended only): `REINFORCEMENTS spawned/budget` with `HOLD`, `DEPLOYING` or `INCOMING`; `LOST THIS WAVE n` when the current wave lost members; `RUN DEGRADED  LOST n` for the run.
- Intermission after a wave with losses: `WAVE n COMPLETE (DEGRADED)` plus the loss count. Victory after any loss: `VICTORY (DEGRADED)` plus `REINFORCEMENTS LOST THIS RUN: n`. Chinese text follows the existing language switch. The presentation has not been viewed.

### 21.7 Test target

`CommercialRogueliteReinforcements` / CTest `RogueliteReinforcements`, linked to `neon_core` with `/W4 /permissive- /utf-8`. Actual registered internal cases: **24** (14 module cases, 10 Simulation cases).

Module cases (real `Enemy`, `Obstacle` and `GameplayConfig` objects): literal table B values, totals and invariants; profiles, Legacy normalization and explicit overrides; limits 0/1/3/6/12/15/16 and partial groups; deadline eligibility held by capacity; count trigger including one living enemy; full warning and markers not being enemies; minimum gap and zero-living acceleration; partial resolution delaying the next group; random failure with deterministic fallback, stable ties and farthest-first; interference exhausting warnings; fifth-pass success then invalid; the hard active-time bound; determinism, selected seeds and no reseed across waves; close, abandon and run reset.

Simulation cases (public interface and `InputCommand` only, fixed seed, bounded preparation, diagnostics on failure): exact per-wave settlement through ten waves with panels only after true completion and zero-length intermission transitions; deadline activation at Playing step 480 with full 60-step warnings; capacity-held eligibility released on the first step with room; count trigger and an empty arena with members still pending; forfeits caused by a spawn-safety margin that covers the world, persisting through a clean wave to a degraded Victory, then cleared by restart, map change and new seed; pause not advancing deadlines or warnings; Gameover dropping pending members and restart; lockstep determinism; format-5 tape rebuilt through the production profile and replayed to an identical event stream; Legacy and Original never reinforcing.

Counts after the owner reconfigures: full CTest 60 targets (59 + 1); the Roguelite targeted set becomes six tests (`RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`). The existing build tree does not contain the new target until it is reconfigured. `RogueliteEncounters` (43) and `RogueliteIntegration` (44) are unchanged; existing Extended tests use limits of 1 or 3 and at most 3 waves, so they receive no reinforcements.

### 21.8 Remaining risks and limitations

1. Nothing has been compiled. MSVC errors or `/W4` warnings are possible.
2. The Simulation cases rely on a scripted test player (nearest visible target, lead aim, grid path when nothing is visible). MSVC's random distributions place enemies differently from any reasoning here, so a case may fail on scenario preparation (for example a wave not cleared within its step budget, fewer than the expected initial enemies, or the empty-arena condition not occurring within one warning). Such failures report diagnostics; they would need scenario adjustment, not weaker assertions.
3. (Superseded by 21.10.) In the first revision the canonical replay case could pass with no reinforcement spawn in the recording; it now requires one.
4. The pre-existing silent skip of initial enemies that fail placement remains a known limitation; reinforcement budgets are not increased to compensate.
5. The enemy-projectile `DamageApplied` event still lacks `targetId`; the coincident-centre zero-direction shot skip is still untested.
6. HUD and overlay presentation, the feel of table B, elites, Boss encounters, overall balance and the 10–15-minute run target are not verified or claimed.

### 21.9 Operations

No build, CMake configuration, test, game, Git, installation, network or memory-write operation was performed, locally or in a cloud sandbox. Acceptance order for the owner: reconfigure → Debug build → Debug targeted (6) → Debug full CTest (60) → Release build → Release targeted (6) → Release full CTest (60) → version-2 manual play.

### 21.10 Focused correction after Codex review (2026-10-06)

**Status at the time (historical, superseded by 21.11 and 21.12): Stage-3 corrections saved; not yet reconfigured, built, or tested.** Scope: `src/core/RogueliteReinforcementSystem.cpp`, `src/core/RogueliteReinforcementSystem.h` (one tuning constant and one private declaration), `exercises/commercial_roguelite_reinforcements.cpp`, and this section plus the stage-3 status lines. D1–D6, the production profiles, table B and all other files are unchanged.

#### 21.10.1 Hard deadline takes precedence over a late release

Problem in the first revision: `update()` advanced members (and could release them) before checking the 307/60 s bound, so a warning that completed on an update crossing the bound still spawned after it.

Implemented precedence, evaluated at the end time of each update (active time since group activation):

- Before the deadline (end time + 1e-6 s < 307/60 s): ordinary transitions only.
- At the deadline (end time within 1e-6 s of 307/60 s): only a member whose full 1.0 s warning completes on this update may be released, and only if its position is still safe. No new placement pass or warning starts. Every member still unresolved afterwards is forfeited, exactly once.
- Past the deadline (end time > 307/60 s + 1e-6 s): nothing is released, even a completed warning. Every unresolved member is forfeited, exactly once.

The tolerance (`ReinforcementTuning::hardDeadlineTolerance = 1e-6`) only absorbs accumulated rounding of the step sum; the warning itself is never shortened. A forfeit still releases its reservation once, counts once wave-locally and run-wide, and records one `ReinforcementForfeited` event; conservation and next-group resolution are unchanged. The release logic was factored into `tryRelease`, used by both the ordinary path and the at-deadline path.

#### 21.10.2 Regression and boundary coverage

`checkHardActiveBudget` keeps the 0.9 s-step case and the 60 Hz case and adds:

- Late-release regression: a safe warning starts at 4.5 s (0.9 s steps) and the next update is 1.5 s long, ending at 6.0 s. Expected: no release and no enemy inserted; exactly one forfeit on the seventh update (key 400, warned position kept); wave-local and run-wide loss 1; degraded; reservation released; no warning, marker or outstanding member; a further update changes nothing.
- Boundary policy: updates of `float(307/60 / 5)` s each. The third warning starts at 4/5 of the bound and completes on the update ending at the bound (within the tolerance). Expected: released on the sixth update, no forfeit, nothing outstanding.

#### 21.10.3 The canonical replay case now requires reinforcements

`checkFormatFiveTapeRebuildsTheProductionRun` still uses the unchanged production profile (no combat value altered). It now records with an evasive test player (the new test-only `Policy::Kite`: fire at the nearest visible enemy while keeping distance, sidestepping enemy bullets and avoiding walls and obstacles) over a fixed, ordered list of six (map, seed) candidates, up to 8 minutes of simulated time each, and uses the first recording that contains a `ReinforcementSpawned` event (recording continues 60 steps past the first spawn). It then requires: a `WaveStarted` for a reinforced wave; at least one spawn; the restored run reproducing every spawn with the same tick, logical member key, real entity id, enemy source kind and position; the complete event-stream comparison; and the existing tape, final-state and legacy-tape checks. If no candidate reaches a spawn, the case reports a failure that lists each candidate's final state and stops.

#### 21.10.4 Counts

Internal cases registered in `RogueliteReinforcements`: **24**, unchanged (the new scenarios are additional checks inside `checkHardActiveBudget`). CTest target count after reconfiguration: 60.

#### 21.10.5 Remaining verification limits

1. Nothing has been compiled or run; MSVC errors or `/W4` warnings remain possible.
2. Whether the evasive test player survives into a reinforced wave on at least one of the six candidates under the production profile is unproven until the owner runs it. A failure would be a scenario-preparation failure with diagnostics, and would call for a different candidate list or a better test player, not for changed combat values or weaker assertions.
3. The other Simulation-case risks listed in 21.8 still apply.

#### 21.10.6 Operations

No CMake, build, test, game, Git, installation, network or memory-write operation was performed, locally or in a cloud environment.

### 21.11 First owner-run results and the empty-arena scenario correction (2026-10-06)

#### 21.11.1 Owner-run results (supplied by the owner; not executed or environment-verified by the agents)

On the 21.10 revision:

- CMake configure: exit code 0.
- Debug build: exit code 0.
- Debug targeted Roguelite tests: **5/6 passed**, 4.54 s, exit code 8. `RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration` and `RogueliteEncounters` passed.
- `RogueliteReinforcements`: one failed assertion, at line 2678 of that revision: "the arena was empty while members were still pending" (in `checkCountTriggerAndEmptyArenaInSimulation`).
- Full CTest regression and the Release configuration have not been run for stage 3.

#### 21.11.2 Diagnosis: scenario preparation, not a production defect

- In the same failing run every other assertion of that case passed. These were: conservation and `living + reserved <= cap` on every step, activation on the first eligible step, wave 4 completing, and deaths == initial + 2. The "no completion while pending" check is evaluated only on an empty-arena step, so it never ran.
- A production defect that completed the wave at living 0 with members pending would have prevented the reinforcements from spawning, so deaths == initial + 2 would have failed. It passed.
- `checkProductionPlanSettlesEveryWave` passed. It asserts on every Playing step that an empty arena always has outstanding members.
- Conclusion: the empty-arena state was never reached. The stationary player, firing from wave start, left at least one initial enemy alive until the reinforcements appeared after their full 1.0 s warning. No production code was changed.

#### 21.11.3 Correction (test file only)

`checkCountTriggerAndEmptyArenaInSimulation` now prepares the state deterministically, with fixed seeds and public inputs only. Combat values, reinforcement timings, production profiles and the shared helpers used by other cases are unchanged.

- For each seed of a fixed ordered list (testSeed, 7, 1337, 424242, 9001, 31337) it reaches wave 4 with the existing test player.
- It then holds fire for at most 400 Playing steps (before the 480-step deadline) until every initial enemy is within 150 px and visible.
- It then fires continuously without moving, so the count trigger activates mid-burst and the last initial enemies die inside the warning.
- The first seed that reaches Playing && living == 0 && outstanding > 0 is the evidence; the search stops there.

The required assertion "the arena was empty while members were still pending" is unchanged and mandatory. If no candidate reaches the state, it fails with a per-seed trace that records:

- initial count and whether the enemies converged;
- activation step and warning-start steps;
- last initial-enemy death and spawn steps;
- forfeits, the empty-arena step and the completion step;
- the position, distance and line of sight of the initial enemies still alive at the first spawn.

Evidence asserted for every candidate run:

- the per-step conservation, plus activation on the first eligible step;
- every reinforcement spawn exactly 60 Playing steps after its warning began, at the warned position;
- wave 4 completed exactly once, and only after every spawn;
- initial-enemy deaths == initial count; reinforcement deaths == 2 (initial and reinforcement ids are tracked separately); no other deaths; no forfeit.

On the empty-arena step it also asserts: no `WaveCompleted`, no core or strengthening offer and no panel state; spawned < budget; every initial enemy already dead; the group already active; and completion later.

New helpers: `allEnemiesCloseAndVisible` and `describeEnemies`, used only by this case.

#### 21.11.4 Counts and status

- Internal cases in `RogueliteReinforcements`: **24**, unchanged.
- Status at the time (historical, superseded by 21.12): test-only correction saved; not yet rebuilt or retested.
- Unverified at the time (resolved by 21.12, where the corrected case passed): whether at least one of the six seeds reaches the empty-arena state under MSVC.
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 21.12 Final stage-3 acceptance (owner-run, 2026-10-06)

All results in this section were supplied by the owner. They were not executed by Claude or Codex, and the agents did not independently verify the environment.

#### 21.12.1 Automated acceptance

| Configuration | Build exit code | Targeted (6 Roguelite tests) | Targeted time / exit | Full CTest | Full time / exit |
|---|---|---|---|---|---|
| Debug | 0 | 6/6 passed | 3.53 s / 0 | 60/60 passed | 17.41 s / 0 |
| Release | 0 | 6/6 passed | 1.42 s / 0 | 60/60 passed | 12.13 s / 0 |

- CMake reconfiguration: exit code 0.
- Targeted tests: `RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`.
- The full regressions used the supplied owner-run procedure: `TEMP`/`TMP` were temporarily set to `out/build/x64-Publish/Testing/RogueliteTemp` and the original variables were restored in `finally`. This is owner-reported execution, not an environment verified by the agents.
- The builds are not claimed to be warning-free.
- These are the results for the revision containing the 21.10 and 21.11 corrections. The earlier stage-3 run (Debug targeted 5/6, 4.54 s, exit code 8, empty-arena assertion failure; 21.11.1) remains recorded as history. Stage-1 and stage-2 timings are separate and unchanged.

#### 21.12.2 Manual trial

- Entry: the Release game with `--roguelite-content-version=2`.
- Owner feedback: "都挺不错的" (overall positive).
- This is positive feedback from the stage-3 manual trial. It is not extrapolated into individual verification of every visual, placement, collision, degraded-completion or timing edge case, nor into a balance or full-game judgement.

#### 21.12.3 Acceptance statement and scope

Stage 3 passed owner-run Debug and Release targeted and full regression acceptance, and the version-2 stage-3 manual trial received positive owner feedback.

The accepted scope is limited to:
- Extended-only bounded Chaser reinforcements using table B;
- production-profile integration (`makeProductionGameplayConfig`, Extended `maximumEnemiesPerWave = 16`);
- the warning and placement lifecycle;
- completion gating;
- bounded forfeiture and persistent degraded reporting;
- the determinism and replay behaviour covered by the current tests.

Default startup remains Original content version 1. Extended content version 2 remains under staged development.

#### 21.12.4 Counts

- `RogueliteReinforcements`: 24 internal cases.
- `RogueliteEncounters`: 43 internal cases.
- `RogueliteIntegration`: 44 internal cases.
- Full CTest: 60 targets. Historical 58- and 59-target records remain historical.

#### 21.12.5 History retained

- First saved revision (21.1–21.9), the hard-deadline precedence and replay corrections (21.10), and the owner-observed empty-arena failure with its test-only scenario correction (21.11) are kept as recorded. Their "not yet built or tested" statuses are historical.

#### 21.12.6 Outstanding

- Elites, Boss encounters, comprehensive balance and the 10–15-minute per-run target are not completed.
- The production enemy-projectile `DamageApplied` event still lacks `targetId`.
- The coincident-centre zero-direction shot skip is still untested.
- The pre-existing silent skip of initial enemies that fail placement remains.

#### 21.12.7 Operations for this documentation update

Only this document was modified (the top-level stage-3 status and summary, and section 21). No code, tests, configuration, `CMakeLists.txt` or assets were changed. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

---

## 22. Extended-v2 combat visual refresh

**Status: Accepted on owner-run Debug and Release targeted and full regression results, with a no-issues version-2 manual trial. See 22.11.** Subsections 22.1–22.8 describe the first saved revision; 22.9 records the subsequent static-review corrections; 22.10 records the owner-observed failure and the focused test correction; 22.11 records the final acceptance. The Lancer elite is not implemented.

*Historical section status (superseded by 22.11):* "Owner-run reconfiguration and Debug build passed; Debug targeted tests passed 6/7 (4.81 s, exit 8). One upward-tail test expectation has been corrected; awaiting rebuild and retest." At that time the batch was not accepted and its visual parameters were unplaytested first-pass values.

### 22.1 Scope and version gate

- New visuals apply only when `ruleset == Roguelite && contentVersion == Extended` (`usesExtendedVisuals`, which uses the existing `rogueliteContentVersionIsExtended`). Legacy and Original-v1 visuals and behaviour are unchanged.
- Presentation only: no change to the core simulation, combat, projectiles, snapshots, replay, event contracts, defaults, existing tests or test-support headers. No new images, fonts, sounds, libraries or dependencies; SDL2 geometry and line drawing only.
- The existing piercing projectile drawing and its fallback are unchanged in every version. Enemy projectiles are unchanged.

### 22.2 Projectiles (`src/sdl/RogueliteVisuals.*`)

- Style selection (`selectProjectileStyle`): enemy projectiles keep the default; the existing piercing gate is kept exactly; under Extended, a player projectile uses the FocusFire needle when the snapshot's selected core is FocusFire with its bonus enabled, or the ArcLink plasma for ArcLink; otherwise the default. Projectiles with unusable bounds keep the default.
- Geometry uses the projectile's actual centre and direction and scales from its bounds (8 px reference, clamped 0.5–3). Decorations never change collision bounds, velocity or damage.
- FocusFire needle: 12 px head, 3 px wide, tapered; warm white `#FFF4E6` core, orange `#FFB14A` edging; 14 px fading trail. No stack-dependent brightening. Zero or non-finite direction: a small centred diamond, no trail.
- ArcLink plasma: 8 × 6 px body, 12 × 10 px soft violet `#B77AFF` halo, small white core, fixed 16 px angular tail behind the bullet (the same for every bullet and every frame; never connected to enemies; no "third bullet" marking). Zero or non-finite direction: body without tail.

### 22.3 Genuine ArcLink discharge (`SdlPresentationEffects`)

- Under Extended, each `ArcDischarged` event with a valid end position creates one timed link from the event's `position` to its `endPosition`. Links originate independently from the primary target; no target-to-target jumps, no extra connections, nothing without a valid end point. The v1/Legacy 0.10 s straight line is unchanged.
- The jagged path (`buildLightningBolt`) keeps both endpoints exactly and has six interior points at most 6 px (and at most a quarter of the link length) from the straight line. Its geometry and spark directions are fixed once at creation from a local hash of the event's own fields (`lightningSeed`); no gameplay random engine is used.
- Obstacle safety: each decorated segment is checked against the snapshot's obstacles; on a crossing the deviation is halved, for up to five halvings, and then the event's own straight link is used.
- Drawing: offset violet glow passes and a white core, with short sparks at both ends; lifetime 0.14 s with a quadratic fade. No screen flash, shake or sound.
- One link is one timed effect. Extended links freeze while paused; reset, restart, map change and return to menu clear them through the existing `reset()` calls. Hit, death and player-damage effects keep their timing.
- `SdlPresentationEffects::update` gained an overload taking a read-only `PresentationVisualContext` (gate, paused, obstacles); the original two-argument overload is kept. Read-only `effectCount()` and `extendedArcLinks()` were added for tests.

### 22.4 Aiming indicators and cursor

- Under Extended and only in actual Playing (`shouldDrawAimingIndicators`), the pink direction line is replaced by:
  - a reticle at the existing logical aim position: four separated off-white `#DCEBF5` arcs (radius 8 px, 54° each, 36° gaps) with dark edging and a small centre dot; no snapping, assistance or prediction;
  - a faint 14 px tapered direction marker starting 6 px beyond the player's body along the actual aim ray (body exit computed from the bounds), stopping short of the reticle and omitted for a zero or non-finite aim.
- Legacy and Original keep the pink line. Input and aiming commands are unchanged.
- Native cursor (`GameApplication.cpp`): hidden only during actual Extended-v2 Playing while the window has mouse focus and the pointer is inside the letterboxed viewport (`shouldHideNativeCursor`, `windowPointToLogical`). It is re-evaluated each frame and again with the state actually rendered, shown again on return to menu and on every loop exit, and never touched for Legacy or Original.

### 22.5 Files

- New: `src/sdl/RogueliteVisuals.h`, `src/sdl/RogueliteVisuals.cpp`, `exercises/commercial_roguelite_visuals.cpp`.
- Modified: `src/sdl/SdlPresentationEffects.h/.cpp`, `src/sdl/SdlGameRenderer.cpp`, `src/GameApplication.cpp`, `CMakeLists.txt`, this document. `src/sdl/SdlGameRenderer.h` was not changed.

### 22.6 Tests

- New executable `CommercialRogueliteVisuals`, CTest `RogueliteVisuals`, linked to `neon_sdl` and `SDL2::SDL2-static` with `/W4 /permissive- /utf-8`.
- Internal cases registered: **17**. They cover the version gate and style selection; enemy and piercing projectiles unchanged; frames and invalid inputs; decoration scale; needle and plasma geometry (rotation, centre, size, stability, fallbacks); lightning endpoints, bounds, stability and selected-seed variation; obstacle-safe paths and the straight fallback; extended link lifetime, fade, pause, reset, no fake links and bounded storage; v1 and unrelated effect timing; reticle and direction-marker geometry including varying body sizes and zero aim; the aiming-indicator gate; the full cursor-policy truth table; letterbox and high-DPI coordinate mapping; software-renderer pixel checks (no window); and a two-Simulation lockstep run showing that feeding events to the visuals changes nothing in the simulation.
- After reconfiguration: full CTest 61 targets (60 + 1, counted from `add_test` entries); targeted Roguelite set 7.
- No existing test or test-support header was changed.

### 22.7 Remaining risks

1. Nothing has been compiled or run; MSVC errors or `/W4` warnings are possible.
2. The pixel checks depend on the software renderer's geometry rasterization; a renderer without geometry support would fail them (the game itself falls back to lines).
3. The lockstep integration case uses real events but is not guaranteed to produce an actual `ArcDischarged` event; discharge-link behaviour is verified with constructed events.
4. Visual readability, the colour and size choices and the cursor behaviour on real displays and focus changes need manual play.

### 22.8 Operations

No CMake, build, test, game, Git, installation, network or memory-write operation was performed, locally or in a cloud environment. `CMakeLists.txt` changed, so the owner must reconfigure the existing `out\build\x64-Publish` multi-config directory before building.

### 22.9 Corrections after static review (2026-10-07)

**Historical status at this correction: Visual-refresh corrections saved; not yet reconfigured, built or tested.** These are static-review findings on the saved code, not owner-observed runtime failures. Scope: `src/sdl/RogueliteVisuals.h/.cpp` and `exercises/commercial_roguelite_visuals.cpp`, plus this section and the visual-batch status line. `SdlPresentationEffects` needed no change. No core code, events, snapshots, replay, gameplay values, existing tests, assets or Lancer work were touched.

#### 22.9.1 Finding 1: rendered decorations were not all obstacle-checked

The first revision validated only the central polyline; the four offset glow passes and the endpoint sparks were drawn unchecked, and a blocked straight fallback could still be drawn.

Correction (`buildLightningBolt`, `drawLightningBolt`, new `segmentTouchesObstacles`):
- The event's own straight segment is checked first. If it touches an obstacle, the link is invalid and suppressed (no link, no effect), never drawn through a wall.
- A decorated core must keep a 1 px clearance from every obstacle (`lightningClearance`); otherwise the clear straight segment is used.
- Each glow pass (+x, −x, +y, −y, 1 px) and each of the eight 4 px sparks is checked against the obstacles once, at creation, and stored with a visible flag; an unsafe pass or spark is omitted. Drawing only uses the stored geometry, so nothing is regenerated per frame.
- Exact endpoints, bounded storage, the deterministic event-field seed and isolation from every gameplay random engine are unchanged.

Test changes:
- `checkLightningObstacleSafetyAndStraightFallback` now uses a legal narrow corridor (straight link 0.5 px from both walls) that requires the straight fallback with the vertical glow passes omitted. It also has:
  - a near-wall fixture where a decorated core must keep 1 px clearance;
  - an obstructed baseline that must produce no link and no effect;
  - a near-wall end-spark fixture where the spark pointing at the wall must be omitted.
- Every glow and spark visibility flag is compared with an independent segment test.
- New case `checkLightningDecorationsStayOutOfObstaclesInPixels` draws these links into an in-memory software renderer and requires the interior of every obstacle to stay black while the link itself is drawn.

#### 22.9.2 Finding 2: the integration case could pass without a real discharge

The first revision's lockstep case never selected ArcLink and could pass with zero `ArcDischarged` events. It was replaced by `checkGenuineArcLinkDischargeIntegration`:
- Two identical Simulations run in lockstep on the same public commands.
- Wave 1 is cleared. The offered ArcLink core is selected by matching its identity on the core panel. The `CoreSelected` event, `selectedCore` and the enabled ArcLink bonus are verified; a missing offer or failed confirmation reports a setup failure and returns.
- Wave 2 produces real direct hits and real secondary discharges. Test-only combat values: enemy contact and projectile damage 0, so the arc charge is never broken; enemy health 60; fast, accurate shots.
- Every genuine `ArcDischarged` event is fed to `SdlPresentationEffects` and must create exactly one new extended link with that event's endpoints. Creation is counted per update from links at full lifetime, not from the net effect count.
- The links are drawn through the real `SdlPresentationEffects::render` path into an in-memory software renderer, and each drawn link must be visible at its origin.
- Gameplay events, presentation events and gameplay snapshot state (state, score, wave, core, arc charge, player, enemies, projectiles) of both runs must stay identical; no compared evidence is discarded.
- It requires at least three direct hits after the selection and at least one genuine discharge.
- Constructed-event unit tests remain but do not substitute for this case.

#### 22.9.3 Counts and risks

- Internal cases in `RogueliteVisuals`: **18** (one pixel case added; the old integration case replaced). Full CTest after reconfiguration: 61; targeted Roguelite set: 7.
- Not compiled or run; whether all cases pass is unknown.
- The genuine-discharge case depends on a fixed seed and a scripted player reaching wave 2 and a discharge with a secondary target within the chain radius. If it cannot, it reports a failure with diagnostics.
- The pixel cases assume the software renderer supports geometry rendering and can be created without a window.
- The narrow-corridor fixture relies on the decorated paths for its five fixed seeds not escaping the 1 px clearance band, which is overwhelmingly likely but is a fixed-seed property.

#### 22.9.4 Operations

No CMake, build, test, game, Git, installation, network or memory-write operation was performed, locally or in a cloud environment.

### 22.10 Owner-observed Debug failure and upward-tail expectation correction (2026-10-07)

- Owner-run CMake reconfiguration: exit 0; Debug build: exit 0. Agents did not execute or independently verify these operations.
- Owner-run Debug targeted tests: **6/7 passed**, **4.81 s**, exit **8**. `RogueliteVisuals` failed in **0.28 s** with one assertion: `upwards tail 1`, reported at the shared `checkPoint` helper (line 71), expected `(98.0000, 58.0000)`, actual `(102.0000, 58.0000)`. Full regression and Release acceptance for this batch have not been reported.
- Cause confirmed by reading the local coordinate transform and independently calculating the point: with centre `(100, 50)`, forward `(0, -1)`, the perpendicular is `(-forward.y, forward.x) = (1, 0)`. Tail point 1 is 8 px behind and 2 px along that perpendicular, giving `(100, 50) + (0, 8) + (2, 0) = (102, 58)`. The old expectation reversed the lateral sign; the production transform agrees with the horizontal and downward geometry conventions already tested.
- Focused correction: in `checkArcPlasmaGeometryStableTail` (line 410), change only the literal expected x coordinate from `98.0f` to `102.0f`. Keep the assertion, tolerance, tail length, stability and behind-the-bullet checks unchanged. No production code, CMake, assets, existing tests or test-support headers changed. Visuals internal cases remain **18**; targeted targets remain **7**; expected full CTest targets remain **61**.
- **Status at the time (historical, superseded by 22.11): test correction saved; awaiting owner-run Debug rebuild and targeted retest.** The prior failure remains recorded and is not rewritten as a pass. Codex edited only the visual test and this document; no build, test, game, Git, installation, network or memory-write operation was performed.

### 22.11 Final visual-refresh acceptance (owner-run, 2026-10-07)

All results in this section were supplied by the owner. They were not executed by Claude or Codex, and the agents did not independently verify the environment. The builds are not claimed to be warning-free.

#### 22.11.1 Automated acceptance

| Configuration | Build exit code | Targeted (7 Roguelite tests) | Targeted time / exit | Full CTest | Full time / exit |
|---|---|---|---|---|---|
| Debug | 0 | 7/7 passed | 3.46 s / 0 | 61/61 passed | 16.62 s / 0 |
| Release | 0 | 7/7 passed | 1.85 s / 0 | 61/61 passed | 12.71 s / 0 |

- CMake reconfiguration: exit code 0.
- Targeted tests: `RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`, `RogueliteVisuals`.
- The full regressions used the supplied owner-run procedure: `TEMP`/`TMP` were temporarily set to `out/build/x64-Publish/Testing/RogueliteTemp` and the original variables were restored in `finally`. This is owner-reported execution, not an environment verified by the agents.
- These results belong to the corrected revision of 22.10: Codex changed only the expected x coordinate of `upwards tail 1` in `checkArcPlasmaGeometryStableTail` from 98 to 102; production geometry and the assertion tolerance were unchanged. The earlier Debug targeted run (6/7, 4.81 s, exit 8; `RogueliteVisuals` failed in 0.28 s on `upwards tail 1`, expected `(98, 58)`, actual `(102, 58)`) remains recorded in 22.10 as history.

#### 22.11.2 Manual trial

- Entry: Release `NeonSiege.exe --roguelite-content-version=2`.
- Owner feedback: "没什么问题" (no issues reported in the trial).
- This is recorded as a trial with no reported issues. It is not individual verification of every visual, pause, cursor, obstacle or scaling checklist item.

#### 22.11.3 Acceptance statement and scope

The Extended-v2 combat visual refresh passed owner-run Debug and Release targeted and full regression acceptance, and the version-2 manual trial reported no issues.

The accepted scope is limited to, within the implemented and tested scope:
- the Extended-only FocusFire needle and ArcLink plasma projectiles;
- the genuine ArcLink discharge visuals;
- the aim marker, reticle and native-cursor policy.

Piercing and enemy-projectile visuals remain unchanged. Default startup remains Original content version 1. This acceptance does not cover the Lancer elite, Boss encounters, comprehensive balance or the 10–15-minute per-run target.

#### 22.11.4 Counts

- `RogueliteVisuals`: 18 internal cases.
- `RogueliteReinforcements`: 24; `RogueliteEncounters`: 43; `RogueliteIntegration`: 44.
- Full CTest: 61 targets; targeted Roguelite set: 7 targets. Earlier target counts remain historical.

#### 22.11.5 Operations for this documentation update

Only this document was modified (the top visual-batch status line and section 22). No code, tests, configuration, `CMakeLists.txt` or assets were changed. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

## 23. Extended-v2 Lancer elite, first batch

**Status: Accepted (owner-run Debug and Release acceptance and positive manual trial; see 23.15).** (Superseded statuses: "Debug build passed; targeted 7/8 (one cover-preparation assertion remaining). Cover preparation correction saved, awaiting rebuild and retest."; "Lancer elite code saved; not yet reconfigured, built or tested."; "Lancer corrections saved; not yet reconfigured, built or tested."; "Debug build passed; targeted 7/8 passed with four assertions failed. Test corrections saved; awaiting rebuild and retest.") 23.1–23.12 describe saved source and static review; 23.13 and 23.14 record the owner-run Debug results and the test corrections. 23.11–23.14 take precedence where they differ from 23.1–23.10. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent, except one read-only `git status` during the correction round (see 23.11.4).

### 23.1 Approved decisions (E1–E6, L1–L6)

- Roguelite + Extended (content version 2) only. Legacy and Original keep their behaviour, random draws and entity ids. Default startup stays Original v1.
- `EnemyKind::Lancer` is appended (Chaser 0, Shooter 1, Lancer 2).
- One planned initial Lancer in waves 6, 8 and 10, replacing one initial Chaser. Table B, the Chaser-only reinforcements and the planned total of 96 are unchanged.
- No Boss, no further elites, no Lancer reinforcements, no cards and no balance changes.
- L1: the body is 1.25 × `config.enemySize` (40 × 40 real collision at defaults; hitbox 24 × 24 with the usual 20 % inset).
- L2: placement order and Chaser fallback as described in 23.5.
- L3/L4: `assets/textures/entities/enemy_lancer.png` is drawn content-fit and upright (never rotated), with linear filtering for `TextureId::EnemyLancer` only.
- L5: render-only afterimages (at most three) of observed committed dash positions.
- L6: `exercises/commercial_asset_catalog.cpp` is changed only from 11 to 12 entries, plus the Lancer id/path and uniqueness assertions.

### 23.2 Values (untested starting points, not balance)

| Item | Value |
|---|---|
| Approach speed | 70 px/s (ordinary chase steering) |
| Activation | player centre ≤ 220 px and clear centre-to-centre line of sight |
| Windup | 0.65 s |
| Dash | 750 px/s, at most 225 px, duration cap 0.30 s |
| Recovery | 1.00 s; 1.60 s after an obstructed dash |
| Cooldown | 0.80 s (chasing) |
| Health | `scaledEnemyHealth(3 × enemyHealth, wave)` = 108 / 117 / 126 in waves 6 / 8 / 10 |
| Dash damage | `scaledEnemyDamage((3 × enemyContactDamage) / 2, wave)` = 17 / 18 / 19 |
| Score | ordinary `scorePerEnemy` |

### 23.3 State machine (`src/core/RogueliteLancerAttackSystem.*`)

- Approach → Windup → Dash → Recover → Cooldown → Approach, at most one transition per step; unused step time is discarded at a transition.
- The Windup→Dash step does not move. Per dash step `dt_eff = min(dt, 0.30 − dashElapsed)` and the request is `min(750 · dt_eff, 225 − travelled)`.
- At 60 Hz with activation on step k: Dash begins on k+39 and moves on k+40..k+57 (18 steps, first request 12.5 px, total 225 px). With the dash ending on step j: Cooldown at j+60 and Approach at j+108; obstructed: j+96 and j+144.
- The direction locks at the windup start (the last valid direction for coincident centres, else (1, 0)). The windup stores the dash origin and the obstruction-clipped predicted distance for the warning.
- One damage attempt per dash; the first contact spends it even when invulnerability rejects the damage. On success: `DamageApplied` and `PlayerDamaged`, then `recordBreak`. There is no passive contact damage; Lancers are routed before the contact fallback.
- State is reset at every wave start and on run reset/restart, and forgotten on death (`applyEnemyDamage`). Pause freezes it (no Playing step runs).

### 23.4 Continuous sweep (`src/core/SweptAabb.h`, `Enemy::sweepMove`)

- The only Lancer dash movement path is the validated `Enemy::sweepMove`; there is no unchecked position setter and `canOccupy` stays private.
- Open-interior semantics: touching, grazing and moving away never obstruct. An obstacle or world edge obstructs when `s_entry ≤ requested` (equality included). The committed distance is `max(0, s_entry − 0.01)`; the earlier 1e-4 snap is removed.
- A validation rejection (non-finite result or a failed `canOccupy`) commits zero movement, is classified `Validation` and ends the dash with the obstructed recovery.
- Damage is evaluated only on the final committed segment against the actual player hitbox (`segmentOpenBoxContact`); a start overlap counts even without movement.

### 23.5 Spawning and the RNG trade-off (`WaveManager`)

- The first `shooterCount` successful placements are Shooters. The next slot tries the Lancer size with the existing bounded random search and every safety check. On failure the same slot falls back to a Chaser of `config.enemySize`, and the Lancer designation carries over to the next slot. If neither placement succeeds, the existing skip is kept.
- Ids are spent only for actual spawns; at most one Lancer per wave.
- Trade-off: from wave 6 onwards Extended spawn layouts diverge from the pre-Lancer Extended layouts, because the Lancer search consumes draws. Waves 1–5 of Extended, and every wave of Original and Legacy, are unchanged. This batch does not claim that it never reduces the old actual spawn count.

### 23.6 Warning geometry and presentation

- The danger region is the Minkowski sum of the predicted clipped segment with the combined runtime hitbox half-extents (12 + 14.4 = 26.4 at defaults), evaluated for the player centre. Reach is 251.4 px axis-aligned and about 262.34 px at 45°.
- `EnemySnapshot` carries the Lancer readout (phase, locked direction, progress, obstructed, predicted distance, dash origin, danger half-extents, maximum health); every other enemy keeps neutral defaults.
- Renderer: danger region during the windup, gold body (texture, or a gold rectangle fallback), up to three fading afterimages, recovery outline (double outline when obstructed) and a health bar. Afterimages live in `LancerAfterimageTracker` (owned by `SdlGameRenderer`), include the final Dash→Recover movement, fade only while Playing, and are cleared explicitly on presentation reset and restart (identity checks are additional protection only).
- Asset loader: the Lancer crop uses visible alpha > 16 (threshold 17), giving the 898 × 984 content box; obstacles keep 24 and everything else keeps 1.

### 23.7 Files

New: `src/core/SweptAabb.h`, `src/core/RogueliteLancerAttackSystem.h`, `src/core/RogueliteLancerAttackSystem.cpp`, `exercises/commercial_roguelite_elites.cpp`.

Modified: `src/core/EnemyKind.h`, `src/core/Enemy.h`, `src/core/WaveManager.h`, `src/core/Simulation.h`, `src/core/Simulation.cpp`, `src/core/GameSnapshot.h`, `src/core/RogueliteContentVersion.h` (comments), `src/sdl/AssetManager.h`, `src/sdl/AssetManager.cpp`, `src/sdl/SdlAssetCatalog.h`, `src/sdl/SdlAssetCatalog.cpp`, `src/sdl/RogueliteVisuals.h`, `src/sdl/RogueliteVisuals.cpp`, `src/sdl/SdlGameRenderer.h`, `src/sdl/SdlGameRenderer.cpp`, `CMakeLists.txt`, `exercises/commercial_asset_catalog.cpp` (narrow L6 change), this document.

Unchanged by design: the images (`enemy_lancer.png`, `enemy_chaser.png`), `GameplayConfig` defaults, `GameApplication.cpp`, event definitions, `ReplayTape`, `GameplayProfile`, `RogueliteReinforcementSystem`, audio, other tests and the support headers.

### 23.8 Tests (`CommercialRogueliteElites`, CTest `RogueliteElites`)

24 internal cases:
- Module (11): tuning and formulas; kinds and runtime hitboxes; danger polygons (axis-aligned, 45°, 3-4-5 and mirrored); edge probes and outside safety against an independent oracle; sweeps (thin wall, no tunnelling, corner, world edges, equality, just beyond, touching and grazing); validation and invalid input; 60 Hz timing; 0.1 s and 0.25 s timing; direction lock, coincident centres and one attempt; forget and reset.
- Spawn (3): Extended/Original/Legacy isolation in waves 1–5 (placements, engine states and ids identical); Lancer legality over three seeds; fallback when 40 px never fits.
- Visual (4): texture registration and filtering; content-fit; afterimage tracker (including a same-identity reset); render-state restoration and the gold fallback.
- Simulation (6), InputCommand only:
  - version isolation in the real Simulation;
  - a real dash hit (17 damage, `DamageApplied` + `PlayerDamaged`, health −17), an invulnerability rejection and a sideways dodge, with the cover invariant (every windup in range with line of sight) and damage only on dash steps;
  - pause freeze (39 Playing windup steps in total);
  - death in Windup (wave 6), Recover (wave 8) and Dash (wave 10), each with a single death, the score and no later events;
  - reset cleanup;
  - the canonical production-profile replay, which must reach wave 6 or later and record a real moving Lancer dash, with an identical replayed event stream and the same first-dash tick (no empty-pass exemption).
- Policies: PreserveElite (FocusFire; never targets the Lancer; fires only along rays that keep clear of it; audits no hit, damage or arc on it and unchanged health) and AdvanceKill (single shots for the last two enemies of a wave, so no stray bullet meets the next wave).

Proposed counts after reconfiguration: full CTest **62** targets; targeted Roguelite set **8** (`RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`, `RogueliteVisuals`, `RogueliteElites`). `CommercialAssetCatalog` now expects 12 entries.

### 23.9 Risks

- Nothing has been compiled; compile errors or warnings are possible.
- Extended wave 6+ layouts change, so existing `RogueliteReinforcements` scenarios that play Extended runs through wave 6+ (for example `checkProductionPlanSettlesEveryWave`) may change outcome. Any change to those tests needs separate authorization.
- The production-profile replay depends on a scripted player reaching wave 6 under production values. If no candidate succeeds, the case fails with diagnostics (by design, with no exemption).
- The scripted Simulation scenarios (isolation, room to dodge, death in Dash) depend on map layout and timing and may need test-side preparation fixes.
- Linear filtering and the alpha crop threshold of 17 need visual confirmation in the game.

### 23.10 Operations

The agent only edited the files listed in 23.7 and read them back. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent. The owner must reconfigure `out\build\x64-Publish` before building, because new sources and a new test target were added.

### 23.11 Corrections after Codex static review (2026-10-09)

These were Codex static-review findings, not owner-observed runtime failures. Corrections were saved in `src/core/SweptAabb.h`, `exercises/commercial_roguelite_elites.cpp` and this document only. Nothing has been reconfigured, built or tested.

**Status: Lancer corrections saved; not yet reconfigured, built or tested.**

#### 23.11.1 Findings and corrections

1. **Open-boundary damage semantics.** `segmentOpenBoxContact` accepted `entry == segment length`, so a segment whose end only reached the open box boundary counted as damage (counterexample: start (0, 0), end (10, 0), player centre (12, 0), half-extents 2). It now computes a genuine intersection of the closed committed segment with the open box: contact needs `enter < exit`, `exit > 0` and `enter < length`.
   - A boundary-only endpoint touch, grazing along a face and touching a single corner are not contact.
   - A boundary crossing followed by positive interior overlap is contact.
   - A strict start overlap is contact (distance 0), including zero movement.
   - This equals "the player centre lies strictly inside the open danger region".
   - The separate obstacle rule is unchanged: forward obstruction when `entry <= requested`, equality included.
2. **Invalid geometry inputs.**
   - `dashDangerPolygon` now rejects a non-unit or non-finite direction, a negative or non-finite length, a non-finite start and a non-positive or non-finite half-extent before any endpoint calculation (count 0). Nothing invalid reaches the hull sort or the renderer, which already skips fewer than three vertices. A valid direction with length 0 still gives the box.
   - `planSweep` additionally rejects a non-finite or non-positive world, a world smaller than the body, and any non-finite or non-positive obstacle rectangle (new `sweepRectIsValid`). A rejected plan is not valid and `Enemy::sweepMove` moves nothing.
   - `segmentOpenBoxContact` treats non-finite input or a non-positive half-extent as no contact.
   - No tolerance that allows penetration was added.
3. **Reset evidence.** The reset case no longer reads `predictedDistance` after isolation, when the new Lancer may already be attacking. It now:
   - takes the initialization evidence in the WaveStarted snapshot of the new wave 6, before any attack step (Approach, progress 0, predicted distance 0, not obstructed, direction (1, 0), origin (0, 0));
   - then isolates the Lancer and verifies a normal attack (39-step windup, one 17-damage hit).
4. **Missing Simulation evidence.** Four new scenarios use the public interface only, with bounded fixed-seed preparation that asserts, prints diagnostics and returns safely:
   - Moving behind real cover during the windup. The player waits at a station near an obstacle; at the windup start it moves in a straight line to a reachable point with no line of sight from the Lancer and outside the danger region. No damage on a covered dash.
   - A genuinely obstructed dash against Crossfire's lower-left bar. The stopped body is flush with the bar face, obstruction stays reported, and the full 1.60 s recovery is counted from the actual stopping step (Cooldown at j+96, Approach at j+144).
   - Build state from real shots: FocusFire stacks built by real hits on the Lancer.
     - A successful dash hit clears them.
     - On the next dash the player is still invulnerable. The contact is found by the independent oracle and rejected, and the stacks are preserved.
     - Invulnerability (3.3 s) then expires inside the same dash/recovery, with no delayed retry.
   - Actual body overlap outside Dash: no passive damage, no self-destruction and unchanged health.
   - The Simulation driver gains an independent per-step Lancer position audit: finite bounds, inside the configured world and no strict obstacle overlap. The dash case requires the audit to have covered all five phases.
   - The core selection is now explicit. A missing required core (FocusFire, or ArcLink for the replay) is recorded and asserted; it is no longer a silent fall-back to option 0. The selected core and its enabled bonus are checked.
   - PreserveElite collateral checks and the production replay requirement (wave 6+ and a real dash) are unchanged.
5. Existing tests other than `commercial_roguelite_elites.cpp` are untouched.

#### 23.11.2 Revised counts

- `RogueliteElites`: **30** internal cases (was 24), in `runAll` order:
  - module: 13 (+`checkSegmentContactExactBoundaries`, `checkInvalidGeometryInputs`);
  - spawn: 3;
  - visual: 4;
  - Simulation: 10 (+`checkSimulationCoverDuringWindup`, `checkSimulationObstructedDashRecovery`, `checkSimulationBuildStateBreakAndRejection`, `checkSimulationBodyOverlapOutsideDash`).
- Proposed CTest counts are unchanged: full 62, targeted Roguelite set 8.

#### 23.11.3 Remaining risks

- Still uncompiled.
- The new scenarios depend on scripted timing and geometry:
  - the cover search may find no reachable cover within 10 cycles;
  - the bar press needs a mostly downward approach within 8 cycles;
  - the rejected contact must fall inside the 3.3 s invulnerability, with expiry before the end of recovery (estimated margins of about 0.5 s on each side).
  - Each fails with diagnostics rather than passing empty.
- In the build case, overlap after invulnerability expiry is reported but not required, because the dash can carry the Lancer clear of the player before expiry.
- `Enemy.h`'s comment on `sweepMove` still lists only the original rejection reasons. It was not edited because `Enemy.h` is outside the correction scope; behaviour follows `planSweep`.
- Production-replay reachability and the risk to existing `RogueliteReinforcements` scenarios through Extended wave 6+ remain as listed in 23.9.

#### 23.11.4 Operations

The agent edited only the three files above and read them back. No CMake, build, test, game, installation, network or memory-write operation was performed. One read-only `git status` was run by mistake while checking a file hash; it changed nothing, but it is reported here because Git operations were not authorized.

### 23.12 Test-evidence gaps closed (static, 2026-10-09)

Codex statically confirmed the 23.11 core corrections and identified three test-evidence gaps. These are static evidence gaps, not runtime failures. Only `exercises/commercial_roguelite_elites.cpp` and this document (top status and section 23) were changed. There were no production changes and no changes to existing tests.

**Status: Lancer corrections saved; not yet reconfigured, built or tested.**

1. **Cover causality (`checkSimulationCoverDuringWindup`).** The previous version accepted any position outside the predicted (clipped) danger region, so an ordinary sidestep out of the lane could count. A cycle now counts as evidence only if it is a genuine covered attack on the same Lancer and the same locked attack. Origin and direction must stay unchanged from the windup start to the end of the dash. All checks use independent geometry: the oracle, with half-extents computed as 30 % of each actual body.
   - At the dash start the player's centre is strictly inside the hypothetical full 225 px danger region computed without obstacle clipping.
   - The segment from the dash origin to the player crosses a real obstacle's open interior. This uses an independent Minkowski test, not the production line-of-sight helper.
   - The dash ends in Recover with the obstruction reported and less than 224 px travelled. Its committed path (origin → current centre) never contains the player on any dash step.
   - That attack causes no `DamageApplied`, no `PlayerDamaged` and no health loss.
   - At least one such attack is required within 12 bounded cycles; the diagnostics list every cycle.
   - Station planning now looks for grazing lanes: the body sweep is clipped by an obstacle while the centre line stays clear.
   - The obstruction and recovery timing evidence of `checkSimulationObstructedDashRecovery` is unchanged.
2. **Rejection followed by vulnerable contact (`checkSimulationBuildStateBreakAndRejection`).**
   - The real-shot build assertions at the rejected invulnerable contact are kept: contact found by the oracle, player invulnerable before the step, FocusFire stacks and target unchanged.
   - After the contact the player walks onto the Lancer with public movement commands.
   - Evidence is now required: at least one step, still in the same attack (Dash or Recover), where invulnerability has expired, the player was vulnerable before the step, and the hitboxes strictly overlap (player centre strictly inside the Lancer's combined box).
   - The attack must then be followed to its end. After the contact there must be no `DamageApplied`, no `PlayerDamaged` and no health loss, and the Lancer must remain alive.
   - Natural FocusFire expiry (1.5 s) after the contact is allowed and is not treated as a damage-triggered break.
3. **Harmless body contact (`checkSimulationBodyOverlapOutsideDash`).**
   - At least 10 hitbox-overlap observations outside Dash are now required with the player not invulnerable before and after the step.
   - The case asserts no passive `DamageApplied`, no `PlayerDamaged`, no health loss during those observations or over the whole walk, no contact self-destruction and unchanged Lancer health.

Setup stays bounded, fixed-seed and fail-fast with diagnostics. No assertion is skipped when a scenario cannot be reached.

**Counts:** `RogueliteElites` still has **30** internal cases (no cases added or removed). Proposed CTest counts are unchanged: full 62, targeted 8.

**Remaining risks:**
- Still uncompiled.
- A genuine covered attack needs a grazing approach. The station planner makes this likely, but the actual chase path decides it, so the case may need more cycles or other stations.
- The vulnerable-contact window in the build case depends on invulnerability (3.3 s) expiring before the end of the same recovery (estimated margin about 0.5 s).

**Operations:** none beyond editing and reading back these two files. No CMake, build, test, game, Git, installation, network or memory-write operation was performed in this round.

### 23.13 Owner-run Debug results and test corrections (2026-10-09)

**Status: Debug build passed; targeted 7/8 passed with four assertions failed. Test corrections saved; awaiting rebuild and retest.**

#### 23.13.1 Owner-run results (supplied by the owner, not executed by the agents)

- CMake configuration: exit code 0, after the owner corrected a working-directory error.
- Debug build: exit code 0.
- Debug targeted Roguelite tests: **7/8 passed**, 14.61 s, exit code 8. `RogueliteElites` failed in 2.87 s with four assertions:
  1. `Lancer 119: no events after its death`: expected 0, actual 1 (old line 2389).
  2. `Lancer 220: no events after its death`: expected 0, actual 1 (old line 2389).
  3. `Lancer 339: no events after its death`: expected 0, actual 1 (old line 2389).
  4. Cover preparation (old line 2752): all 12 cycles reported `station=1 found=0 covered=0 obstructed=0 reached=1 damage=1`.
- Full regression and Release acceptance have not been run or reported.

The static-review history in 23.11 and 23.12 is unchanged.

#### 23.13.2 Confirmed defect: death-event attribution (test only)

Codex verified the production order, which is unchanged:
- `resolveRoguelitePlayerProjectiles` calls `applyEnemyDamage` first, which records `DamageApplied` and, for a lethal hit, `EntityDied`.
- The resolver then records `ProjectileHit` for that same lethal projectile, targeting the now-dead enemy, in the same tick.

The test treated every later array index as post-death activity, so each of the three deaths counted its own lethal `ProjectileHit`. This was a defect in the test audit, not in production.

Correction (`killLancerInPhase`, `checkSimulationDeathInEveryPhase`):
- The death step records a `DeathRecord`: the EntityDied index and tick, plus the lethal `DamageApplied` on this Lancer immediately before EntityDied in the same tick, with its value.
- Exactly one legitimate settlement is required and identified. It must match:
  - the same tick;
  - type `ProjectileHit`;
  - source kind Projectile, with a valid id that is not the Lancer;
  - target kind Enemy, with the Lancer's id;
  - the lethal damage value.
- The lethal projectile must not appear in any later event (it is spent).
- Every other later event that names the Lancer as source or target is unexpected. It is reported with event type, tick, source and target kinds and ids, and value. Same-tick events and `ProjectileHit` events are not ignored wholesale.
- These checks are kept: the intended pre-lethal phase, exactly one `EntityDied`, exact score settlement and removal from the snapshot. They are joined by exactly one `EnemyDied` presentation, both in the death step and over the whole run (new `Driver::allPresentations`).

#### 23.13.3 Cover preparation (correction not yet proven)

Cause: the station planner assumed an activation pose about 210 px from the station. The real chase and player travel did not produce that pose, so `station=1` did not show that the station was reached or that the actual lane had usable cover; `found=0` in every cycle.

Correction (`checkSimulationCoverDuringWindup`, `searchCoverRoute`, `coverStations`, `CoverEvidence`, `TrialRun`):
- **Base.** Every route starts from the same well-defined moment on the asserted run: the isolated Lancer has just finished a dash and stands in Recover.
- **Routes.** A bounded, deterministic list of up to 48 distinct waiting stations, nearest first: points just outside each obstacle corner, on both faces, at normal offsets 28/40 px and tangential offsets −24/0/24/48 px. Each route is tried on an ordinary copy of the Simulation through InputCommand only. There are no position setters, no new maps and no production changes.
- **Actual geometry.** At each actual windup start (up to three per route), a reachable cover point is searched from the real locked origin and direction, the real clipped prediction, the real player position and a movement budget of 30 steps. If one exists, the player moves straight to it and the attack is judged.
- **Diagnostics.** Each route reports planned station, station reached, windups, actual windup distance and outcome. The search summary gives stations, reached, windups and cover attempts.
- **Replay.** The first route with a genuine covered attack is replayed command for command on the asserted run.
- **Evidence.** The genuine-cover evidence is required there again, for the same Lancer and the same locked attack:
  - the player is inside the hypothetical unobstructed 225 px danger region;
  - a real obstacle blocks the origin-to-player segment (independent test);
  - the dash is obstructed short of its full distance and its committed path never reaches the player;
  - there is no `DamageApplied`, `PlayerDamaged` or health loss;
  - Lancer positions stay legal throughout.
- If no route succeeds, the case fails with compact diagnostics. Ordinary sideways dodging, zero qualifying attacks and the bar-stop case are not accepted as substitutes.
- The previous 12-cycle loop and the 210 px station planner were removed.

This correction is unproven until rebuilt and retested. Risk: no station route may produce a grazing lane that admits genuine cover on this seed and map. The diagnostics then show where each route stopped.

#### 23.13.4 Counts and operations

- `RogueliteElites`: still **30** internal cases. Proposed CTest counts unchanged: full 62, targeted 8.
- Only `exercises/commercial_roguelite_elites.cpp` and this document (top status and section 23) were changed. No production code or existing tests were changed.
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent in this round.

### 23.14 Second owner-run Debug result and cover-preparation correction (2026-10-09)

**Status: Debug build passed; targeted 7/8 (one cover-preparation assertion remaining). Cover preparation correction saved, awaiting rebuild and retest.**

#### 23.14.1 Owner-run results (supplied by the owner, not executed by the agents)

- Debug rebuild: exit code 0.
- Debug targeted Roguelite tests: **7/8 passed**, 11.75 s, exit code 8.
- `RogueliteElites` failed in 2.98 s with **one** assertion: the cover input search (old line 3003).
- The three death-audit failures of 23.13.1 no longer appeared, so the 23.13.2 correction is unchanged.
- Cover diagnostics: `stations=48 reached=48 windups=144 coverAttempts=0`. Many actual windups had a player distance of 0 or 1 px.
- Full regression and Release have not been run or reported.

The first owner-run failure set (four assertions, 23.13.1) and this result are both kept as history.

#### 23.14.2 Cause

- **Close-contact cycles.** Every route started next to the Lancer, which had just dashed through the player, and the stations were the corner points nearest the player. Each wait ended with the Lancer catching up and winding up at 0–1 px: the player was waiting a few dozen pixels away while the Lancer recovered and chased.
- **Unusable lanes.** For most of those lanes the clipped distance was the full 225 px. Then the full region and the clipped region coincide, so no point can be inside one and outside the other. Those windups were cover attempts in name only.
- **Over-strict planning.** The planning legality check used the full 48 px body padded by 3 px. That rejects legal positions next to a face, where the game only tests the movement hitbox (12.5 % inset).

#### 23.14.3 Correction (test-only)

Functions: `playerPositionLegal`, `CoverSearchStages`, `findCoverStaged`, `hideStations` and `searchCoverRoute`, all new or replaced. `checkSimulationCoverDuringWindup` is unchanged except for the diagnostics it receives.

- **Separation and approach near a real obstacle.**
  - Hiding stations are legal player positions 20 px off an obstacle face (2 px clear of the movement hitbox), at five fractions along each face.
  - A station qualifies only if the segment from the current Lancer position crosses that obstacle and the station is at least 160 px from the Lancer.
  - The player leaves the recovering Lancer, walks to the station, and keeps moving there through any attack it does not use.
  - The Lancer must then come around an end of the obstacle. It first gains line of sight with a lane that grazes the corner, which is the geometry where the body sweep is clipped while the centre line is clear. Usually a short move along the face then puts the obstacle back between origin and player.
  - Production ranges, speeds and timers are unchanged.
  - The list is bounded at 40 stations, deterministic, and sorted nearest first.
- **Windup qualification.** Every actual windup records origin, direction, player distance and the clipped distance. A lane whose clipped distance is the full 225 px is reported as unusable (`clipped-lane-is-full-225`) and is not counted as a cover attempt.
- **Staged rejection diagnostics.** For every searched windup, the counts of candidate points passing each stage are reported:
  1. inside the full region;
  2. outside the clipped region;
  3. origin-to-player segment blocked;
  4. legal player body (the game's movement-hitbox rule);
  5. reachable by a straight legal path within the movement budget, `min(140, moveSpeed · 36/60 − 4)` px.

  The search summary counts how often each stage was the limiting one, which identifies the geometric constraint if preparation still fails.
- **Planning margins.** Margins were reviewed. They only make the planned point robust to the player's movement quantisation:
  - 4 px inward of the full region and outward of the clipped region;
  - the blocked test must also hold at ±3 px probes;
  - the grid is refined to 2 px;
  - the player now stops within 2 px of the target.

  The final `CoverEvidence` is exact and unchanged.
- **Search and replay.** The search is still bounded and deterministic, on ordinary Simulation copies through InputCommand only. The selected commands are replayed on the asserted run, which must again show the original genuine-cover proof:
  - same Lancer and locked attack;
  - player inside the unobstructed 225 px region;
  - a real obstacle blocks the origin-to-player segment;
  - the dash stops before reaching the player;
  - no `DamageApplied`, `PlayerDamaged` or health loss;
  - legal positions throughout.
- Still Crossfire and the fixed test seed only; no maps, setters or production backdoors were added.
- There is no substitute: no sidestepping and no bar-stop case. If no route succeeds, the case fails and names the limiting constraint.
- The passing death-audit correction (23.13.2) is unchanged.

#### 23.14.4 Counts, risks and operations

- `RogueliteElites`: still **30** internal cases. Proposed CTest unchanged: full 62, targeted 8.
- Risks:
  - Unproven until rebuilt and retested.
  - The Lancer's obstacle avoidance decides which end it rounds and whether it is in Approach, rather than Cooldown, when it first gains line of sight. If it gains sight during Cooldown, the later activation lane may not graze the corner.
  - Debug runtime of the search grows with the number of routes tried: up to 40 routes × 840 steps, plus 2 px candidate grids at each windup.
- Only `exercises/commercial_roguelite_elites.cpp` and this document (top status and section 23) were changed. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 23.15 Final Lancer acceptance (owner-run, 2026-10-09)

All results in this subsection were supplied by the owner. Claude and Codex did not execute or independently verify any of these acceptance operations or the environment. The builds are not claimed to be warning-free.

#### 23.15.1 Configuration

- The first configuration attempt failed with exit code 1. PowerShell was in `C:\Users\王继毅`, so `-S .` selected that directory. This was a working-directory error, not a source-code defect.
- Reconfiguration with the absolute project path succeeded, exit code 0.

#### 23.15.2 Automated acceptance

| Configuration | Build exit code | Targeted (8 Roguelite tests) | Full CTest |
|---|---|---|---|
| Debug | 0 (corrected revision rebuilt) | exit code 0 (see below) | 62/62 passed, 39.16 s, exit 0 |
| Release | 0 | 8/8 passed, 4.83 s, exit 0 | 62/62 passed, 28.74 s, exit 0 |

- Debug targeted: after the supplied eight-target command, the owner reported "Debug roguelite tests exit: 0". The Debug targeted pass summary and elapsed time were not supplied, so no "8/8" summary or duration is recorded for Debug.
- Targeted tests: `RogueliteCatalog`, `RogueliteProgression`, `RogueliteCombat`, `RogueliteIntegration`, `RogueliteEncounters`, `RogueliteReinforcements`, `RogueliteVisuals`, `RogueliteElites`.
- Full regression procedure: `TEMP`/`TMP` temporarily pointed to `out/build/x64-Publish/Testing/RogueliteTemp`, and the original variables were restored in `finally`. This is owner-reported execution, not an environment verified by the agents.

#### 23.15.3 Manual trial

- Entry: Release `NeonSiege.exe --roguelite-content-version=2`.
- Owner feedback: "挺不错的" (positive).
- This is recorded as positive manual-trial feedback only. It does not claim individual verification of every phase, collision boundary, cover scenario, texture, afterimage, pause or reset checklist item.

#### 23.15.4 Retained history

Nothing earlier is rewritten as a pass:
1. First corrected-revision Debug targeted run: 7/8, 14.61 s, exit 8. `RogueliteElites` failed in 2.87 s with four assertions: three death-event audit failures (Lancers 119, 220, 339) and one cover-preparation failure (23.13).
2. Second Debug targeted run: 7/8, 11.75 s, exit 8. `RogueliteElites` failed in 2.98 s with one remaining cover-preparation assertion (23.14).
3. The static findings and corrections (23.11, 23.12), the death-event attribution correction (23.13.2), the cover-search revisions (23.13.3, 23.14.3) and the disclosed accidental read-only `git status` (23.11.4) are kept as recorded.

#### 23.15.5 Acceptance statement and scope

The Extended-v2 Lancer elite, first batch, passed owner-run Debug and Release acceptance, and the version-2 manual trial gave positive feedback.
- Debug: build exit 0, targeted exit 0, full 62/62.
- Release: build exit 0, targeted 8/8, full 62/62.

The accepted scope is limited to the current Extended-only Lancer implementation and the scenarios covered by the current tests:
- spawning;
- active dash combat;
- sweep and danger-region geometry;
- damage and invulnerability;
- cleanup and reset;
- presentation;
- replay evidence.

Default startup remains Original content version 1. Extended content version 2 remains under staged development. This acceptance does not cover Boss encounters, comprehensive balance or the 10–15-minute per-run target.

#### 23.15.6 Counts

- `RogueliteElites`: 30 internal cases.
- `RogueliteVisuals`: 18; `RogueliteReinforcements`: 24; `RogueliteEncounters`: 43; `RogueliteIntegration`: 44.
- Full CTest: 62 targets; targeted Roguelite set: 8 targets. Earlier target counts remain historical.

#### 23.15.7 Operations for this documentation update

Only this document was modified: the top latest-status line, the section 23 status line and this subsection. No code, tests, configuration or assets were changed. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

## 24. Bastion terminal Boss encounter — saved, not executed

Date: 2026-10-10 (Asia/Shanghai). Implemented directly by Codex after the owner
approved the five remaining decisions and requested direct implementation.
The owner will run all acceptance commands, one step at a time.

### 24.1 Authorization and verification boundary

- Extended roguelite only, with `maximumWaves == 10`. Original/Legacy gameplay,
  startup defaults, production profile, ordinary wave budgets and replay format 5 remain unchanged.
- The approved Boss image already exists. This code batch does not modify images.
- No CMake configuration, build, test, game, Git, installation, network or memory
  operations were performed. Reading, editing and static source inspection only.
- `CommercialRogueliteBosses` / `RogueliteBosses` is registered in source. After
  owner reconfiguration, expected full CTest count is 63 and targeted Roguelite count 9.
  This is not evidence that the existing build directory has registered the target.
- All previous acceptance and failure histories are retained. No warning-free,
  runtime-correctness, balance, performance or 10–15-minute-run claim is made.

### 24.2 Encounter lifecycle and owner decisions

Wave 10's ordinary enemies and reinforcement members settle first. `WaveCompleted(10)`
is emitted once and the scheduler closes. Explicit entry cleanup removes ordinary
projectiles, melee/Lancer state and focus/arc progress; no healing is added.

Inactive -> Marker (1.5 s) -> Emerging (1.0 s, targetable, harmless) -> Active.
One-time rage: living health <= 30% of runtime maximum. An active Ram/Nova finishes
with its original timers, then Roar (1.2 s) -> Rally (1.2 s) -> enraged Active.
Call windup is interrupted and pending normal members are cancelled. A lethal hit
does not trigger rage. Player death has precedence over rage, spawns and Victory.

Boss placement uses a deterministic farthest-first 40 px grid, revalidated at warning
end. At most three relocation warnings (1.0 s each); exhaustion emits
`BossPlacementFailed` and enters appended `EncounterFault`, never Victory.
The fault accepts same-seed whole-run restart or menu return; no fault high-score save.

On Boss death: cancel ring, pending volley and markers, clear Boss bullets and current
ordinary enemy bullets. Living minions remain and may fire again. Victory requires
their deaths too. Encounter completion is recorded once. Abandonment is cancellation,
not placement forfeiture. Reset/restart/map changes clear the encounter.

### 24.3 Trial tuning and bounded work

- Body 64 px; stalk 55 px/s. Default health 840; ordinary score per real death.
  Extreme custom health values are saturated, with a positive Boss-health minimum.
- Ram: clear centre LoS, 180 < distance <= 340; locked windup 0.9/0.75 s;
  600 px/s, maximum 360 px and 0.6 s. Recovery 1.4/1.0 s, obstructed 2.4/1.8 s.
  One 24-damage attempt; invulnerability rejection spends it.
- Nova: distance <= 220, centre locked; windup 1.2/1.0 s; ring front 32 -> 240,
  380 px/s, width 28, one 19-damage attempt. Swept open bands, obstacle-interior
  centre cover. Expansion uses seconds, not hard-coded step counts.
- Circular volley: 12 directions spaced 30 degrees, alternating 0/15 degree offset.
  Bullet body 12 px, speed 200 px/s, damage 12, lifetime 6 s; three reflections,
  destruction at fourth wall contact. Obstacles/world are swept continuously.
  Simultaneous blocked axes are deduplicated, one reflection; 0.01 px back-off.
  Maximum six processed segments per update, with visible diagnostic counters.
- Each bullet is consumed on genuine player contact even if invulnerable. Exact
  projectile/player IDs are recorded. Ring and bullets have separate attempt budgets.
- Stalk after recovery is mandatory, 1.2/0.7 s. Timed transitions discard unused dt.
  Nominal Nova release interval is >= 4.247/3.147 s. Old volleys are NOT cleared at
  new release. Reserve all 12 slots before windup; pool 48 includes reservations.
  Existing bullets update/expire first; newborn volleys move and age next step.
  Final partial-lifetime travel is swept before expiry.
- Call: allocate 2 Chasers + 1 Shooter; windup 0.8 s, spawn warnings 1.0 s,
  recovery 0.8 s; ready 9 s after that recovery. Runtime enemy size and wave-10 scaling.
  Initial placement starts a full warning; relocation restarts it (normal 3, rage 5).
- Normal living+pending <= 15; total living+pending <= 24 with nine rage slots.
  Normal cumulative ALLOCATION <= 60, no refunds; rage allocates six Chasers and
  three Shooters once, then no further summons. Failed members emit forfeits and
  persistent encounter degradation rather than silently reducing the batch.
- Member conservation: allocated = pending + spawned + cancelled(rage/death/abandon)
  + forfeited. Entity IDs are spent only when spawns/volleys actually commit.
- Ordinary projectile pool stays 64. The default-period five-second-window analysis
  including orphaned bullets has a conservative 57 bound; custom/large-dt configurations
  are not covered by that numerical bound. Actual pool skips are counted separately.
- Planned ordinary total stays 96; encounter allocation <= 70 (Boss + 60 + 9).
  Actual spawns may be smaller because of cancellation/placement failures.

### 24.4 Asset and dynamic visuals

`assets/textures/entities/enemy_boss.png`: owner-approved 1254 x 1254 RGBA image,
1,573,673 bytes. SHA-256:
`31C4864A3258E422365CBE8C5A07C0C8E17BE3F957FFF6928BCA7DE3EABBC733`.
Alpha > 16 content: x 50–1203, y 131–1139 (1154 x 1009).
Appended `EnemyBoss` texture, 13 catalog entries, alpha cutoff 17, Boss-only
addition to linear filtering. Contain-fit within the body, upright, no distortion.

Code-drawn red/white bullets with dark edges and reflected tails/sparks;
orange full shockwave band with bright leading edge and obstacle clipping;
clipped Ram danger polygon, <=3 real-position dark-red afterimages, wall sparks
and recovery outline; brighter pulsing reactor after rage. No new attack textures.
Boss health bar, spawn markers, degradation text and explicit fault menu.
All renderer/texture modulation changes are restored; pause freezes render-only ages.
One volley emits 12 attributed shot game events but only one shot presentation/audio cue.

### 24.5 Files and existing-test scope

New: `src/core/RicochetSweep.h`, `src/core/RogueliteBossEncounter.h/.cpp`,
`exercises/commercial_roguelite_bosses.cpp`.

Modified: `EnemyKind.h`, `GameState.h`, `GameEvent.h`, `GameSnapshot.h`,
`Simulation.h/.cpp`, `GameApplication.cpp`, `AssetManager.h/.cpp`,
`SdlAssetCatalog.h/.cpp`, `RogueliteVisuals.h/.cpp`, `SdlGameRenderer.h/.cpp`,
`CMakeLists.txt`, this document.

Existing tests: asset catalog 12 -> 13 with exact Boss ID/path and uniqueness;
the reinforcement full-plan ledger keeps every ordinary-wave assertion and
accounts for encounter IDs/deaths separately, while the driver must finish the Boss;
owner separately authorized the two Lancer texture-policy assertions to include
Boss, retaining all earlier texture checks and the other Lancer cases.

Unchanged: images, GameplayConfig defaults, GameplayProfile, SweptAabb,
ReplayTape, PresentationEvent enum, ordinary projectile attribution and public
test-support header. No position/health/attack-state Simulation test backdoors.

### 24.6 New tests and outstanding validation

The new target currently registers 30 internal cases: tuning/gates/threshold;
partial lifetime; reflections 1–3/contact 4; corner deduplication; thin-wall sweep;
invalid starts and exact open boundaries; ring cover; marker/Emerging timing;
revalidation/fault; sampled legal placement on every preset map; full volleys at
60 Hz, 0.1 and 0.25 s; normal/rage composition
and conservation; Call cancellation/lethal threshold; abandonment/completion;
visible forfeits; bounded module stress; actual Simulation entry/cleanup;
pause/reset/fault restart; real-shot rage and completion; exact bullet provenance
with ring-free route search and command replay; rendering-state restoration;
afterimage pause/reset; mandatory canonical production-profile Boss replay;
old/new volley coexistence; single Ram attempt; orphaned ordinary bullets;
real invulnerable bullet consumption; short-run/Legacy isolation; actual Boss-caused
Gameover precedence and whole-run restart; combined Nova
dodge searched on an ordinary Simulation copy and replayed with assertions.

These cases are SAVED, NOT EXECUTED. Canonical production replay uses unchanged
profile values, four fixed seeds, up to 600 s per candidate, and requires actual
Ram travel or a genuine attributed volley. Trial lockstep is not a replacement.

Known risks: compiler diagnostics unknown; scripted preparation and production
replay reachability unproven; close-range Nova routes depend on map geometry;
runtime performance and high-load rendering not measured; warning readability,
reactor alignment/filtering and fight duration require owner playtesting. The
ordinary enemy-bullet targetId defect remains a separate task. Comprehensive
balance and the 10–15-minute run target are unfinished.

Next owner step: reconfigure the existing `out/build/x64-Publish` directory with
absolute source/build paths. Wait for that result before Debug build, then targeted
9/full 63, Release build and targeted/full, then version-2 manual play.

### 24.7 First owner-run Debug result and focused test corrections (2026-10-10)

**Status: Corrections saved; awaiting owner rebuild and retest.** Boss mechanics and the production replay have not passed acceptance.

#### 24.7.1 Owner-run results (supplied by the owner, not executed by the agents)

- CMake configuration: exit code 0.
- Debug build: exit code 0.
- Debug targeted: **7/9 passed**, 7.82 s, exit code 8.
  - `RogueliteElites`: one assertion failed: `catalog has 12 entries`, expected 12, actual 13 (line 941).
  - `RogueliteBosses`: two assertions failed:
    1. The Simulation fault fixture (old lines 383–386: `worldBounds = {0,0,50,50}`, `maximumEnemiesPerWave = 0`) never reached `EncounterFault`.
    2. The canonical production replay found no candidate reaching the Boss. Every candidate died first:
       - seed 1337: wave 7, HP 0;
       - seed 7: wave 6, HP 0;
       - seed 424242: wave 7, HP 0;
       - seed 31337: wave 7, HP 0.
- Full regression and Release acceptance have not been run.

#### 24.7.2 Confirmed defect: stale catalog count (test only)

`EnemyBoss` intentionally raised the texture catalog to 13 entries. In `exercises/commercial_roguelite_elites.cpp`, the expectation and label changed from 12 to 13: `catalog has 13 entries`, still an exact equality. Every Lancer identity, path, registration, filtering and alpha-threshold assertion is unchanged.

#### 24.7.3 Confirmed defect: unreachable Simulation fault fixture (test only)

**Cause:**
- `WaveManager` advances `currentWave_` only when `spawnedCount > 0`.
- `Simulation::startNextWave` returns false when nothing spawns.
- Boss entry requires ordinary wave 10 to complete.

With `maximumEnemiesPerWave = 0` the run therefore never left wave 0, and the encounter could not start.

**Correction** (`checkSimulationPlacementFault`, called from the registered `checkSimulationPauseResetAndFault`; helpers `faultGeometry`, `faultDiagnostics`):
- **Configuration:** the trial configuration with:
  - a 200 × 200 world;
  - a legal player start at (76, 76);
  - `playerSpawnSafeMargin = 0`;
  - the production per-wave maximum of 16, asserted.
- **Why waves still play:** ordinary waves (32 px bodies, 40 px Lancers, reinforcements) use the configured margin, so they can still be placed. The run genuinely plays waves 1–10 through `InputCommand` and reaches the Boss marker.
- **Why no Boss body fits:**
  - The player body is clamped inside the world, so its left edge px is in [0, 152].
  - The Boss's fixed 96 px protected square spans [px − 96, px + 144].
  - A 64 px body inside [0, 200] would need px ≥ 160 to fit wholly to the left, or x ≥ 144 (so x + 64 ≥ 208 > 200) to fit wholly to the right. Above and below are the same.
  - No position works.
- **Re-checked every step during the marker phase:** the four free strips must be < 64 px, and an exhaustive integer enumeration of 64 px candidates must find zero legal positions.
- **Preconditions required:**
  - `BossEncounterStarted` exactly once;
  - `WaveCompleted(10)` exactly once;
  - wave 10, still Playing, phase Marker.
- **Fault evidence required:**
  - `EncounterFault` with phase Fault;
  - 3 relocations;
  - one `BossPlacementFailed`;
  - one `GameStateChanged(EncounterFault)`;
  - no `BossSpawned`, no Boss entity, no completion.
- **Kept checks:**
  - frozen player, progress and relocation count under movement input;
  - pause ignored with no state-change event;
  - whole-run same-seed restart to wave 1 with the encounter and score cleared.
- **On preparation failure:** prints state, wave, encounter phase, relocations, enemy count, player position and event counts.
- **Dependency:** the fixture relies on the encounter's fixed 96 px Boss margin being independent of the configured ordinary-spawn margin, as the encounter code specifies.

The module-level fault test is kept and is not a substitute.

#### 24.7.4 Unresolved: production-replay reachability (preparation revised, not proven)

`checkCanonicalProductionReplay` now uses a bounded, test-only look-ahead pilot:
- **Card choice:** ArcLink, then FocusFire, as core. ArmorCore, then MobilityCalibration, FireRate, DamageBoost as strengthening.
- **Fire:** aims at the nearest visible enemy with a first-order lead; reloads when empty.
- **Movement when a threat is near.** A threat is an enemy or enemy bullet within about 320–340 px, a Boss bullet within 360 px, or a Boss Ram/Nova in progress. Every 8 steps the pilot scores the previous movement, standing still and 8 directions. It holds each candidate for 20 steps on an ordinary copy of the real Simulation. Damage taken dominates the score, then death, then kills, then closeness to enemies and walls.
- **Movement when calm:** closes in on the nearest enemy.
- **Unchanged:** production values (`makeProductionGameplayConfig`), with only seed and preset map varying.
- **Candidates:** a bounded list of five (Crossfire 1337, Crossfire 7, BrokenDistrict 424242, SplitCorridors 31337, Crossfire 20261010), at most 15 game-minutes each.
- **Per-candidate diagnostics:** map, seed, state, wave, max wave, HP, steps, Boss phase, attack evidence, core, decisions, rollouts, damage taken, last damage source.
- **Evidence still mandatory:**
  - the real Boss encounter reached;
  - actual Ram travel or a genuine Boss-owned volley;
  - format-5 serialisation and restore checked against the agreed production profile;
  - per-step state, event and presentation streams identical to a reference run.

Whether any candidate survives to the Boss is unknown until the owner reruns it. If none does, the remaining option is the owner-approved fallback, an owner-recorded production tape. No such fixture exists and none has been invented. If it is needed, the procedure is:
1. Record a Release run with `--roguelite-content-version=2`, the agreed production profile and a fixed preset map and seed, that reaches the Boss and shows a real Ram or volley.
2. Save the format-5 tape.
3. Add it as a test fixture with its SHA-256, after separate authorisation.
4. Validate it exactly as above: header identity, deterministic replay, identical streams and a real Boss attack.

#### 24.7.5 Counts, risks and operations

- **Counts:** `RogueliteBosses` 30 internal cases; `RogueliteElites` 30; proposed CTest unchanged at 63 full / 9 targeted.
- **Risks:**
  - nothing rebuilt or retested;
  - the fault fixture's wave progression in a 200 × 200 world is not yet observed;
  - the pilot's survival is unproven;
  - its look-ahead adds Debug runtime, up to roughly 20× the stepped game time while threats are near, across up to five candidates.
- **Changed files only:**
  - `exercises/commercial_roguelite_elites.cpp` (catalog count);
  - `exercises/commercial_roguelite_bosses.cpp` (fault and replay preparation);
  - this document (latest status and section 24).
- **Unchanged:** production code, assets, configuration defaults, `GameplayProfile`, `ReplayTape`, `CMakeLists.txt`, test support and other tests.
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 24.8 Previous revision accepted; tuning and visual-feedback revision (2026-10-10)

**Status: Tuning corrections saved; awaiting owner rebuild and retest.** Boss balance is not accepted.

#### 24.8.1 Owner-run acceptance of the previous revision (supplied by the owner)

These results belong to the revision of 24.7 and do not validate the changes below.
- CMake configuration: exit code 0.
- Debug: build exit code 0; targeted **9/9**, 13.12 s, exit 0; full CTest **63/63**, 25.38 s, exit 0.
- Release: build exit code 0; targeted **9/9**, 2.65 s, exit 0; full CTest **63/63**, 12.27 s, exit 0.
- Boss playtest feedback: the Boss was too weak.

#### 24.8.2 Approved changes (implemented, not executed)

- **Nova:**
  - The ring cap goes from 240 to **1200 px**, and the expansion speed from 380 to **950 px/s** (exactly 2.5 times).
  - The initial radius stays 32 px, the band 28 px, the damage 19. Pre-release windups (1.2 s normal, 1.0 s enraged) and the one-attempt rule are unchanged.
  - **Expansion time:** (1200 − 32) / 950 ≈ 1.229474 s. That is about 2.246 times the old 0.547368 s, not twice.
  - **At 60 Hz:** 74 expansion steps after the release step; 13 steps at dt = 0.1 s; 5 at dt = 0.25 s.
  - **Swept band:** time-based. The final step clamps exactly to 1200 and discards unused time.
  - **Shared tuning:** the values live in `BossTuning` (`ringStart`, `ringEnd`, `ringSpeed`, `ringWidth`, `ringDamage`, `ringDuration`), used by the core code, the renderer and the tests.
- **Movement and release origin:**
  - The Boss still stands still through the windup and the release step.
  - On every expansion step it then keeps its ordinary 55 px/s chase. No other action can start until that Nova has finished and recovered.
  - The new `ringOrigin` is captured from the actual Boss centre on the release step. Ring damage, cover, drawing and the 12-bullet volley all use it, and it never changes during that Nova.
  - The windup preview uses the action origin. Because the Boss stands still until release, this is the same point; tests assert the equality.
  - The Ram lane keeps its own `origin`.
- **Rendering:**
  - The windup shows a faint full-reach warning, the 1200 px boundary and the 28 px start band, each with obstacle shadows so cover agrees with the damage rule.
  - The active Nova draws the actual 28 px damage band with a white leading edge around `ringOrigin`. The segment count does not depend on the radius, and off-screen parts are clipped by SDL.
  - Volley lane previews keep their unchanged 240 px length.
- **Boss body:**
  - The body goes from 64 to **72 px**. At defaults the hitbox is 43.2 px (half 21.6), the combined Ram half-extent with the default player is 36 px, and the sweep inflation is 36 px.
  - Initial placement, relocation, entity construction (from the placement bounds) and the Ram prediction and sweep (from runtime bounds and hitboxes) all use the runtime size.
  - The Ram warning now derives its half-extents from the runtime Boss and player bodies instead of a 19.2 px literal.
  - The sprite stays upright and contain-fit; the PNG is unchanged.
  - The Lancer is unchanged.
- **Rage flash (render-only):**
  - On the observed transition of `rageTriggered` to true, the whole sprite (or the missing-texture fallback rectangle) flashes red.
  - Exactly three cycles of 0.2 s red + 0.2 s normal, 1.2 s in total, counted in Playing time; pause freezes it.
  - It triggers once per observed Boss identity, including when rage is queued behind a finishing action. It never repeats for Roar or Rally, and a Boss first seen already enraged never flashes.
  - The enraged reactor pulse resumes after the flash.
  - Texture and renderer state are restored after drawing.
  - The flash is cleared on Boss removal, identity (seed, map or id) change, restart, and presentation reset (menu return).
  - It adds no stun, invulnerability, collision, timer or damage change.
- **Unchanged:**
  - HP 840 and the rage threshold of 252 or below;
  - stalk speed;
  - the volley (12 bullets, 30°, 0°/15° alternation, 200 px/s, damage 12, 6 s, three reflections, consumed on the fourth wall contact);
  - pools 48 and 64, with older volleys not cleared;
  - summons (2+1 and the single 6+3 rage batch, none after rage), budgets, reservations, retries and degradation;
  - Ram values;
  - score, healing, hosting, minions surviving Boss death, completion, EncounterFault, high-score exclusion;
  - Legacy and Original, default startup;
  - replay format 5, generic enemy-projectile attribution, images and asset registration.
- **Replay divergence:** Extended-v2 behaviour from the end of wave 10 onwards differs from older development tapes. The replay format and content version are unchanged.

#### 24.8.3 Map passage finding

Computed from the catalog with a 72 px body, counting edge passages wider than 72 px and narrower than 144 px:
- **80 px:** SplitCorridors has four (above and below each wall) and BrokenDistrict has one (above its first bar).
- **100–122 px:** BrokenDistrict has five more.
- **Crossfire:** its narrowest edge passages are 120 px (six). It has no 80 px edge passage, contrary to the stated premise.

The 8 px clearance in the 80 px passages does not by itself prove navigation.

#### 24.8.4 Tests (`RogueliteBosses`, 34 internal cases, previously 30)

**Updated:**
- Preset placement now expects 72 px bodies.
- The placement-fault proof is restated for B = 72: px ≥ 168, or x + 72 ≥ 216 > 200, is impossible. Enumeration uses the runtime body.
- Sprite contain-fit is checked at 72 px.
- Volley birth is checked at `ringOrigin`, equal to the windup preview.
- **Bullet attribution:** the 1200 px ring now normally hits first. That hit is attributed to the Boss with value 19. A later lane bullet still applies after the 0.5 s invulnerability. The verified bullet hit stays mandatory, and the health delta must equal the attributed damage.
- **Combined Nova dodge:** replaced the obsolete 275 px outrun with genuine cover.
  - Search on ordinary Simulation copies finds a route behind a real obstacle from the immutable release origin.
  - The asserted run must show all 12 shots and at least one step where the band swept the player's hitbox distance while an obstacle blocked the origin-to-player segment (independent geometry).
  - It must also show no uncovered sweep, no player damage, Boss movement during the expansion, and an origin that never changes.

**New:**
- `checkNovaTimelineAndReleaseOrigin`: 1200, 950 and the derived duration; step counts 74 / 13 / 5, checked against an independent accumulation; the time-based radius each step; previous-radius continuity; the exact final clamp; a stationary windup; release origin = preview = actual centre; the origin immutable while the Boss moves.
- `checkBossBodyAndRamGeometry`: 72 px body, 43.2 px hitbox, 36 px combined half-extent, and a Ram prediction independently derived from the 72 px body.
- `checkBossPassageTraversal`:
  - Covers every narrow edge passage of the three maps using the real 72 px Boss `Enemy::update` chase, as used in Stalk, Cooldown and Nova expansion.
  - Per passage: straight runs in both directions and corner approaches in both directions.
  - Legal endpoints; every step finite, inside the world and clear of obstacles; the body inside the passage band; the far side reached within a bound.
  - Expects exactly five 80 px passages, and prints diagnostics on failure.
- `checkRageFlashPresentation`: three red→normal and two normal→red transitions in 1.2 s; pause freeze; single trigger; no re-flash for Roar or Rally; no stale flash after removal or reset; red fallback pixel; texture and renderer state restored.

**Still mandatory:** the canonical unchanged-profile production replay reaching a real Boss attack, with state, event and presentation comparison. It is unchanged.

**Proposed CTest counts:** still 63 full / 9 targeted.

#### 24.8.5 Files, risks and operations

- **Changed:** `src/core/RogueliteBossEncounter.h`, `src/core/RogueliteBossEncounter.cpp`, `src/sdl/RogueliteVisuals.h`, `src/sdl/RogueliteVisuals.cpp`, `exercises/commercial_roguelite_bosses.cpp`, and this document (latest status and section 24).
- **Not changed:** `Simulation.h/.cpp` and `SdlGameRenderer.h/.cpp`, because the existing spawn, routing and clearing paths already carry the runtime body and the tracker. Also untouched: assets, `GameplayProfile`, configuration defaults, `SweptAabb`, shared `Enemy` navigation, `CMakeLists.txt`, test support and other tests.
- **Risks:**
  - Nothing compiled or run.
  - Passage traversal by the existing local avoidance is unproven until the owner runs it; if a fixture fails, the diagnostics are the evidence.
  - Finding a cover route depends on the Legacy-map obstacles near the windup position.
  - A full-reach warning plus band drawing near 1200 px is not performance-measured.
  - The stronger Nova changes difficulty and production-replay survival.
  - Balance remains untested.
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 24.9 Owner-observed Nova cover-test failure and test-only correction (2026-10-14)

**Status: Cover-test correction saved; awaiting owner rebuild and retest.**

#### 24.9.1 Verified facts (owner-reported)

- Debug build: exit code 0.
- Debug targeted: **8/9**, 14.13 s, exit code 8.
- `RogueliteBosses` failed one assertion in 7.77 s: `commercial_roguelite_bosses.cpp:705`, "a real full Nova has a sampled cover route".
- Every reported route showed `shots=12 covered=0 damaged=1 finished=1`.
- No other `RogueliteBosses` assertion failed:
  - passage traversal;
  - Nova timing and origin;
  - rage flash;
  - the canonical production replay (the seed-7 candidate reached a real Boss attack).

  Those cases are unchanged.
- Full regression and Release have not been run for the current revision.

#### 24.9.2 What the log does and does not establish

- **Established:** the old preparation found no passing route.
- **Not established:** that cover is broken, or that a safe route exists.
- **Ambiguous:** the single `damaged` flag did not distinguish the ring, a Ram, Boss bullets or other sources.
- **Partial inference:** `covered=0` on every route means the band never swept a covered player. Together with damage on every route, this is consistent with the ring reaching the player uncovered, but it was not attributed.
- **Inferred preparation causes (not proven):**
  - The preparation walked straight at the Boss, so the selected windup could begin with the player very close.
  - Distant cover goals then had to be reached against a 950 px/s band.
  - Routes were straight or went round one corner, with clearance checked against the selected obstacle only.

No production defect is established, and no production change was made.

#### 24.9.3 Correction (`checkSimulationCombinedNovaDodge` and test-only helpers)

- **Independent cover oracle.** `segmentCrossesInterior` is a slab test written for the test. It requires a positive-length crossing of the open interior: touching a face, touching a corner or ending on a face is not cover; passing through, or starting inside, is. Oracle sanity assertions cover each of these cases. The production `segmentOpenBoxContact` is no longer used as the expected cover result. The hitbox distance-interval evidence is kept.
- **Pre-positioning before the windup.**
  - Candidates, in a fixed order: the default (Legacy) run, then Crossfire, SplitCorridors and BrokenDistrict with the trial seed.
  - Each reaches the active Boss through real waves.
  - Then, for every obstacle, an ordinary Simulation copy moves the player, through InputCommand only, to a legal point 26–44 px behind that obstacle as seen from the Boss, aligned with the Boss along the face. It re-plans when that point moves by more than 24 px.
  - **Route planning:** breadth-first search over an 8 px grid of legal player centres. Legality is the game's movement-hitbox rule against ALL obstacles, with the full body inside the world. Moves are 8-connected without corner cutting.
- **Selected attack:** the first Nova windup that starts with the player settled at cover and vulnerable. The player then holds still for that same Nova until its recovery finishes.
- **Replay.** The selected command list is replayed on the asserted run, and the same windup is matched by step index.
- **Diagnostics per attempt:**
  - map, obstacle, route length, waypoint progress and re-plans;
  - windup step and origin, release origin and step;
  - player position and distance at windup;
  - shots;
  - first covered sweep and first exposed sweep;
  - first damage event (tick, source kind and id, target, value), classified as Boss ring/Ram, this Nova's bullet, other projectile or other enemy.

  Volley shots are associated with the same Boss id and Nova index.
- **Mandatory evidence on the asserted run, for the same Nova:**
  - player vulnerable at windup start;
  - exactly 12 verified Boss volley shots of that Nova index;
  - at least one band sweep over the covered player and zero uncovered sweeps, with the release band, every expansion step and the final clamped step all evaluated;
  - no player `DamageApplied`, no `PlayerDamaged`, no health loss;
  - release origin equal to the windup origin and immutable;
  - the Boss moving during the expansion;
  - legal player positions;
  - the same Nova finishing its recovery.
- **No fallback.** If no candidate qualifies, the case fails with the compact diagnostics. The assertion is not removed or relaxed, and a sidestep is not accepted.

#### 24.9.4 Counts, risks and operations

- **Counts:** `RogueliteBosses` still has 34 internal cases; CTest stays at 63 full / 9 targeted.
- **Risks:**
  - Whether any candidate produces a qualifying Nova is unproven.
  - Ricocheting bullets may still reach a covered player before recovery ends.
  - Search runtime is bounded but not measured: four maps, every obstacle, up to 45 s of game time each, with grid re-planning.
- **Changed:** only `exercises/commercial_roguelite_bosses.cpp` and this document (latest status and section 24).
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 24.10 Previous revision accepted; rage-pacing revision (2026-10-14)

**Status: Rage-pacing revision saved; awaiting owner rebuild and retest.** Balance and pacing are not accepted.

#### 24.10.1 Owner-run acceptance of the previous revision (supplied by the owner)

These results belong to the 1200 px Nova / 72 px body / rage-flash revision with the 24.9 cover-test correction. They do not validate the changes below.
- Debug: build exit 0; targeted **9/9**, 13.97 s, exit 0; full CTest **63/63**, 20.59 s, exit 0.
- Release: build exit 0; targeted **9/9**, 1.90 s, exit 0; full CTest **63/63**, 7.66 s, exit 0.
- Manual play: the owner questioned the stops during the rage transition and between casts.

#### 24.10.2 Approved changes (implemented, not executed)

- **Threshold:** rage now triggers once, when the living Boss first reaches 40 % or less of its actual maximum health: `health * 10 <= maximum * 4` in 64-bit arithmetic. That is 336 of the unchanged 840. A dead Boss, including one killed by several hits in the same step, never enrages, because the check runs after damage resolution and before the death settlement.
- **Remaining rage pauses:** only these three.
  - Ram windup: 0.75 s.
  - Nova + volley windup: 1.0 s.
  - Obstructed Ram recovery: 0.30 s, counted from the obstruction step.
- **Removed in rage:**
  - the unobstructed Ram recovery;
  - the Nova recovery;
  - the 0.7 s attack-free Stalk interval;
  - the Roar and Rally phases (no longer entered; their enum values are kept);
  - any ordinary Call windup or recovery.
- **Next action:** selected on the next Playing step after an action ends, via one transition per step, with no recursion and never more than one volley in a step. If nothing is eligible, the ordinary legal chase continues.
- **Normal mode is unchanged:**
  - Stalk 1.2 s;
  - windups: Ram 0.9 s, Nova 1.2 s, Call 0.8 s;
  - recoveries: Call 0.8 s, Ram 1.4 s, obstructed Ram 2.4 s, Nova 1.3 s;
  - Call cooldown 9 s.

  These values are now shared `BossTuning` constants.
- **Actions already in progress when rage triggers:**
  - A windup committed before the threshold keeps its scheduled duration; the new `windup_` member stores it when the windup starts.
  - A running Ram or Nova finishes its actual motion or expansion, and the rage recovery rules apply at its end.
  - An ordinary recovery loses its remaining wait. The exception is an obstructed Ram, which keeps 0.30 s in total from its obstruction step, or nothing more if that time has already passed.
  - An ordinary Call windup is interrupted, as before.
  - Emerging keeps its full no-attack second; crossing the threshold during Emerging changes pacing only.
- **Rage summons:**
  - One 6 Chaser + 3 Shooter batch, allocated once; pending normal summons are cancelled; no Calls or batches afterwards.
  - The markers keep their full 1.2 s ground warning and the existing placement, relocation, retry, reservation and visible-forfeit rules.
  - They now advance independently while the enraged Boss moves and attacks.
  - Markers placed during Emerging start once the Boss is Active.
- **Flash:** presentation only and unchanged: 3 x (0.2 s red + 0.2 s normal), frozen by pause. It delays no action and grants no invulnerability.
- **Unchanged:**
  - body 72 px, stalk speed 55 px/s, HP 840;
  - Nova 1200 / 950 / 32 / 28 / 19, immutable release origin, movement during expansion;
  - Ram motion and damage;
  - volley 12 / 200 / 12 / 6 s / three reflections, full-volley reservation, older volleys kept;
  - pools 48 and 64;
  - minion caps and accounting;
  - one attempt per Ram or ring;
  - pause, death cleanup, Gameover precedence, reset, EncounterFault, minions surviving Boss death, Victory;
  - Legacy and Original, default startup;
  - assets, replay format 5, the ordinary bullet-attribution issue;
  - action ranges and the anti-repeat rule.
- **Not modified:** `Simulation`, `SdlGameRenderer` and `RogueliteVisuals`. The Roar/Rally drawing and HUD titles in the renderer become unreachable but are harmless.

#### 24.10.3 Recomputed bullet capacity (rage)

The old bound relied on a mandatory Stalk interval and no longer applies.

- **Consecutive enraged Novas at 60 Hz:**
  - release step R;
  - expansion on R+1 to R+74, where it ends straight in Stalk;
  - selection at R+75;
  - 60 windup steps;
  - next release at R+135, so release-to-release is 2.25 s.
- **Bullet life:** a bullet committed at R ages from R+1 and is removed at R+360.
- **Worst case at a selection:** at the selection at R+345, volleys R, R+135 and R+270 are alive, giving 36 live bullets plus 12 reserved = **48**, exactly the pool. A volley is therefore never deferred at 60 Hz.
- **Larger dt:** every phase lasts at least its nominal time, so release-to-release is at least 1.0 + 1.2295 s. For dt up to about 0.68 s the bound stays at 3 volleys = 48. Beyond that, the existing full-volley reservation refuses the Nova (counted in `volleyDeferred`), so there are no partial volleys and no overflow.
- **Pools are unchanged:** 48 (Boss) and 64 (ordinary). The ordinary-pool argument is unchanged: the rage batch is still one batch of 3 Shooters, with no Calls after rage.

#### 24.10.4 Tests (`RogueliteBosses`, 41 internal cases, previously 34)

- **Updated expectations:**
  - threshold 336 enrages and 337 does not (formerly 252/253);
  - an interrupted Call now continues in Active/Stalk while enraged, instead of entering Roar;
  - the real-Simulation rage case also asserts immediate rage and a pause freeze of the enraged Boss, its action progress and the rage-marker warnings.
- **New cases:**
  - `checkRageThresholdFortyPercent`: exact 40 %, custom maximums, an overflow-safe check at INT_MAX, a single trigger, and no rage on a same-step lethal hit.
  - `checkNormalPacingUnchanged`: normal step counts 72, 74, 78, 48 and 48, plus the Stalk wait of 72.
  - `checkRagePacingTimings`:
    - Nova windup 60, expansion 74, no recovery, one-step Stalk;
    - Ram windup 45, unobstructed end straight to Stalk;
    - obstructed recovery exactly 18 steps, including with an explicit wall.
  - `checkRageCrossingInProgress`:
    - a committed Nova windup keeps 72;
    - a running Ram completes and then follows the rage rules;
    - a Nova recovery ends right after the threshold;
    - an obstructed recovery totals 18 steps, or ends at once after 30.
  - `checkRageMarkersWhileBossActs`: the Boss acts before the markers spawn; the markers warn for at least 72 steps; 9 spawn (6 + 3) with no forfeit and no later allocation.
  - `checkRageFasterVolleys`: full volleys, release-to-release 135 steps, older volleys alive, live + reserved at most 48, no deferral.
  - `checkRageDeathAndReset`: death cancels the 9 pending members with no later spawn; reset clears rage.
- **Unchanged:** the genuine Nova cover evidence and the mandatory canonical production replay.
- **Proposed CTest counts:** 63 full / 9 targeted.

#### 24.10.5 Files, risks and operations

- **Changed:**
  - `src/core/RogueliteBossEncounter.h`;
  - `src/core/RogueliteBossEncounter.cpp`;
  - `exercises/commercial_roguelite_bosses.cpp`;
  - this document (latest status and section 24).
- **Risks:**
  - Nothing compiled or run.
  - At 60 Hz the Boss pool reaches exactly 48 in the worst case.
  - Rage markers spawning while the Boss rams through their spots may relocate.
  - The step-count expectations depend on float accumulation at exact boundaries.
  - Faster rage pressure changes difficulty; production-replay survival and pacing feel are unverified.
- No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

#### 24.10.6 Static finding: recovery cancellation timing (2026-10-14)

This is a Codex static-review finding, not an owner-observed runtime failure.

**Finding.** When rage removed a running recovery, `checkRage` shortened `recovery_` but left the attack in Recover. Another actor step was then needed just to reach Stalk, which delayed action selection by one step, including for an obstructed recovery already past 0.30 s. This contradicted immediate cancellation and next-step selection.

**Correction** (`RogueliteBossEncounter::checkRage`, test only otherwise):
- A non-obstructed Recover enters Stalk immediately.
- An obstructed Recover keeps the 0.30 s deadline measured from the obstruction step. If the deadline has already passed, it enters Stalk immediately; otherwise it stays in Recover for the unexpired part only.
- `checkRage` never selects or executes an attack. An eligible action is selected on the next actor step.
- Committed windups, running attacks, normal timings and the one-transition-per-actor-step convention are unchanged.

**Test change** (`checkRageCrossingInProgress`):
- The snapshot is now checked immediately after `checkRage`, with no extra tick.
- Ordinary Nova recovery and an already-expired obstructed recovery must already be in Stalk. With a Nova arranged to be eligible, the next actor step must be NovaWindup.
- An unexpired obstructed recovery must still be in Recover and end exactly at obstruction + 0.30 s (18 snapshots).

**Counts:** `RogueliteBosses` still has 41 cases; CTest stays at 63 / 9.

**Status:** saved, unbuilt and untested. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

### 24.11 Final acceptance of the corrected rage-pacing revision (owner-run)

All results in this subsection were supplied by the owner. Claude and Codex did not execute or independently verify these operations or the environment. The builds are not claimed to be warning-free, and no new CMake configuration result was reported for this revision.

#### 24.11.1 Automated acceptance

| Configuration | Build exit code | Targeted (9 Roguelite tests) | Full CTest |
|---|---|---|---|
| Debug | 0 | 9/9 passed, 14.68 s, exit 0 | 63/63 passed, 20.83 s, exit 0 |
| Release | 0 | 9/9 passed, 2.05 s, exit 0 | 63/63 passed, 8.61 s, exit 0 |

- The full regressions used temporary project-local `TEMP`/`TMP`, restored in `finally`, as the owner reported.
- These results belong to the corrected rage-pacing revision, which includes the Codex-reviewed recovery-cancellation timing correction in 24.10.6.

#### 24.11.2 Manual trial

- The owner completed the manual trial and reported "试玩结束，暂无其他建议" (trial finished, no further suggestions).
- This is recorded as a completed trial with no further suggestions. It is not exhaustive edge-case verification and not proof of comprehensive balance.

#### 24.11.3 Acceptance statement and scope

The corrected rage-pacing revision passed owner-run Debug and Release targeted (9/9) and full regression (63/63) acceptance, and the owner completed the manual trial with no further suggestions.

The accepted scope is limited to:
- the 40 % rage threshold (336 of 840, one-time, no posthumous rage);
- the retained rage Ram windup (0.75 s) and Nova + volley windup (1.0 s);
- the 0.30 s obstructed-Ram recovery, counted from the obstruction step;
- the removal of every other rage action pause (unobstructed Ram recovery, Nova recovery, Stalk interval, Roar/Rally stop and Call actions);
- the concurrent one-time 6 + 3 rage summons with full 1.2 s ground warnings;
- the recovery-cancellation timing correction reviewed by Codex (24.10.6).

Everything else is as previously accepted in 24.8–24.9. The following are not accepted: comprehensive balance, the 10–15-minute run target, and distribution testing, which has not started or passed. Default startup remains Original content version 1.

#### 24.11.4 Counts

- `RogueliteBosses`: 41 internal cases.
- Full CTest: 63 targets. Targeted Roguelite set: 9 targets.

#### 24.11.5 History retained

Every earlier failure and correction in sections 24.1–24.10 is kept as recorded and is not rewritten as a pass. That includes the 7/9 Debug result (24.7), the 8/9 cover-test failure (24.9) and the static timing finding (24.10.6).

#### 24.11.6 Operations for this documentation update

Only this document was modified: the top latest status and this subsection. No code, tests, assets, configuration or build files were changed. No CMake, build, test, game, Git, installation, network or memory-write operation was performed by the agent.

## 25. Free Windows x64 public test release — preparation and package checks

Status: **First release package created and launch-tested by the owner; Lancer/Boss provenance confirmed and documentation updated. Repackaging, itch client validation, remaining rights review and publication approval are pending.** See 25.7. The top-of-document preparation status and earlier subsection statuses predate this update; their pending packaging work now refers to the revised package.

This section adds packaging and documentation files only. No source, test, CMake, configuration, dependency, image or audio file was changed, and the frozen executable was not rebuilt. The executable default remains Original v1 (content version 1); content version 2 is selected only by the launch argument `--roguelite-content-version=2`. CRT linkage (dynamic MSVC runtime) and the console subsystem are unchanged.

### 25.1 Stages, kept separate

1. **Accepted gameplay (owner-run, recorded in 24.11).** Debug: build exit 0, targeted 9/9 (14.68 s), full 63/63 (20.83 s), exits 0. Release: build exit 0, targeted 9/9 (2.05 s), full 63/63 (8.61 s), exits 0. Manual trial completed with no further suggestions. Not claimed: warning-free builds, comprehensive balance, the 10–15-minute run target.
2. **Owner-reported distribution test (not re-verified by the agent).** The owner reports that running from an independent directory and from an extracted copy of the test ZIP succeeded, and that another computer completed the game without reported issues. The second computer's OS, hardware, installed runtime, transfer hash and process exit code were not reported and are not recorded here.
3. **Release-preparation files saved (this section, static review only).** See 25.3.
4. **Packaging and client validation.** First package creation and extraction/launcher success are owner-reported in 25.7. Repackaging after the provenance update and itch.io desktop-app validation remain pending.
5. **Future explicit publication approval (pending).** A successful packaging run is technical evidence only; it is not legal clearance and not approval to publish.

### 25.2 Frozen baseline

| Item | Size | SHA-256 |
| --- | --- | --- |
| `out/build/x64-Publish/Release/NeonSiege.exe` | 2,742,272 B | `BC1D86E4183BB3F67EB68453E72EAECD4C5683B10C76BD0901AA46EBA1F1EFB8` |
| `out/distribution-tests/NeonSiege-v2-test-20261014-174333-649.zip` | 17,960,812 B | `D26D6CD34702836BA3F159014A9714C324F8D669B9FB9F020902E59BE09879FA` |

The accepted test ZIP holds 31 files: the executable, a launcher, 27 runtime assets (13 textures + 14 audio files) and 2 asset documentation files. Read-only checks by the agent: the ZIP's executable equals the frozen executable, and all 27 runtime assets on disk are byte-identical to the ZIP entries after path normalisation (`\` → `/`). The raw central directory holds 34 entries: 31 files plus 3 directory entries. 29 of the 31 file entry names (everything under `assets`) and all 3 directory entry names contain backslashes; only `NeonSiege.exe` and `Start-v2.cmd` do not. The accepted ZIP is kept as is and its hash is unchanged. `tools/package_release.ps1` normalises these names when it reads the accepted ZIP and writes new entries with `/`. (Corrected in 25.6; the first version of this paragraph wrongly said the entries used `/`.)

### 25.3 Saved files

New:

- `release/Start-v2.cmd` — resolves its own folder and runs `NeonSiege.exe --roguelite-content-version=2`; pauses with the exit code only on a non-zero exit.
- `release/.itch.toml` — one `[[actions]]` entry: `name = "play"`, `path = "NeonSiege.exe"`, `args = ["--roguelite-content-version=2"]`, `platform = "windows"`. No API scopes and no prerequisites entry. Written against https://itch.io/docs/itch/integrating/manifest-actions.html; behaviour in the itch.io app is untested.
- `release/README.txt` — Chinese and English player notes: free Windows x64 test build, extract the whole archive, use `Start-v2.cmd`, Microsoft Visual C++ x64 runtime prerequisite (no Visual Studio, no System32 DLLs shipped), controls taken from the input code, generic `%APPDATA%` save location, font fallback, console window, flashing warning, limitations, feedback via the future itch.io comments.
- `release/THIRD_PARTY_NOTICES.txt` — notices copied unchanged from the local dependency files: SDL2, SDL_image, SDL_mixer, SDL_ttf (zlib); HIDAPI (BSD-style option); SDL2 libm (Sun), yuv2rgb (BSD 3-clause), `controller_type.c` (Valve), `SDL_rotate.c` (Schiffler), `SDL_qsort.c` fallback (Gareth McCaughan, zlib; added in 25.6); stb_image v2.30 (MIT / Unlicense); FreeType 2.13.2 under the FTL with the 2023 credit line and full `FTL.TXT`; FreeType BDF/PCF/`fthash.c` notices; bundled zlib 1.3 in the FreeType gzip module. It states that it is not a licence for Neon Siege itself.
- `tools/package_release.ps1` — authored, **not executed by the agent**; initially unexecuted, subsequently owner-run as recorded in 25.7. Requires an owner `-BuildLabel` (labels reading as "1.0" are rejected); verifies the frozen executable and the accepted ZIP, compares the 27 runtime assets byte-for-byte against the ZIP, allows the approved asset-document updates, stages an explicit allowlist under a new `out/release-staging/` folder, writes `MANIFEST-SHA256.txt` (excluding itself), writes a new ZIP under `out/releases/`, re-reads it, and prints its path, size and SHA-256. It never deletes or overwrites and never builds, installs, runs, uploads or publishes.
- `docs/itch-store-page-draft.md` — page text drafts, proposed settings, generative-AI disclosure draft, screenshot/cover checklist and open release gates.

Modified:

- `assets/ASSET_SOURCES.md` — new record for `enemy_lancer.png` and `enemy_boss.png` with sizes and hashes; initially unknown source/service/date/terms were marked pending. Source confirmation and the terms review were added in 25.7; exact model and generation dates remain unspecified. Images unchanged.
- `assets/README.md` — texture list now includes the Lancer and Boss textures.
- This document — new latest status and this section; sections 1–24 unchanged.

Planned release payload (34 files + manifest): `NeonSiege.exe`, `Start-v2.cmd`, `README.txt`, `THIRD_PARTY_NOTICES.txt`, `.itch.toml`, the 27 runtime assets, `assets/README.md`, `assets/ASSET_SOURCES.md`, plus `MANIFEST-SHA256.txt`.

### 25.4 Open gates

- Application/window icon batch (section 26): the icon build passed owner-run
  automated and manual acceptance and the packaging guard now expects that
  executable (26.6). The draft's existing uploaded ZIP is still the older
  icon-free package; a new owner-run package and archive validation are needed.
- Repackage the updated provenance document, record the new ZIP path, size and SHA-256, and verify that new package. First-package success is preserved in 25.7.
- Validate the itch.io app launch through `.itch.toml`.
- Microsoft Visual C++ x64 runtime is a documented prerequisite only; no runtime is bundled and no prerequisite identifier is declared.
- Owner review of the generated-art terms and any reference-input rights. Lancer and Boss sources are now confirmed and current official terms/disclosure guidance reviewed (25.7); no blanket legal clearance or exclusive copyright is asserted.
- Owner review of the third-party notices.
- Save folder path contains the developer name (`SDL_GetPrefPath` organisation); the README describes it generically. Owner decides whether this is acceptable.
- Unsigned executable (SmartScreen), console window, CJK font availability on non-Chinese Windows: documented, not resolved.
- Screenshots and cover not captured.
- Source revision for the frozen executable to be recorded by the owner.
- Explicit publication approval.

### 25.5 Operations for this update

Read-only inspection and hashing of project, dependency and `out/` files, and a static PowerShell parse of `tools/package_release.ps1` (0 parse errors; the script was not run). No CMake, build, test, game, packaging, Git, installation, network, upload or memory-write operation was performed by the agent.

### 25.6 Codex review corrections (saved, static only)

Status: **Release-preparation corrections saved; packaging, itch client validation, rights confirmations and publication remain pending.**

Codex's read-only review found three errors in the first version of this section's files. Each was checked read-only and corrected; only `release/THIRD_PARTY_NOTICES.txt`, `docs/itch-store-page-draft.md` and this section were modified.

1. **SDL_qsort.c is compiled in.** The first notices file said this fallback was compiled out on Windows. That inference came from `SDL_config_windows.h`, which this CMake build does not use. The generated Release configuration (`out/build/x64-Publish/_deps/sdl2-build/include-config-release/SDL2/SDL_config.h`, line 92) has `/* #undef HAVE_QSORT */`. Codex also reports that the Release dependency log names that configuration, and that `SDL_qsort.obj` contains `pivot_big`, `qsort_nonaligned` and `qsort_aligned`; the agent did not re-check the log or the object file. The notices now list SDL_qsort.c among the compiled components. They reproduce verbatim the source's SDL note and Gareth McCaughan's comment, including "Copyright (c) 1998-2021 Gareth McCaughan" and the zlib terms (SDL_qsort.c lines 66–136). No binary obligation beyond the source terms is claimed.
2. **Accepted ZIP entry names use backslashes.** The first version of 25.2 said the entries used `/`. That check used Python `zipfile`, which on Windows silently turns `\` into `/` in entry names. A raw central-directory read gives 34 entries (31 files + 3 directory entries). 29 file names and the 3 directory names contain backslashes. 25.2 is corrected. The accepted ZIP was not rewritten and its hash is unchanged; the asset comparison (27/27 identical after normalisation) stands.
3. **Selection nodes in the store draft.** The draft said an upgrade card is chosen between every wave. Codex reports the actual nodes: a core after wave 1; strengthening after waves 2, 3, 4, 6, 7 and 8; no selection after waves 5 and 9. The English and Chinese descriptions and the screenshot checklist now say this.

Not changed in this correction: `release/README.txt` (outside the authorised scope) still says "upgrade card choices between waves" / "波次间的升级卡牌选择". That does not state "every wave", but it is less precise than the store draft. It is listed as a follow-up for owner/Codex decision.

Operations: read-only inspection of the SDL source, the generated `SDL_config.h` and the accepted ZIP's raw central directory, and edits to the three files above. No code change, CMake, build, test, game, packaging, Git, installation, network, upload or memory-write operation was performed.

### 25.7 Owner package check and generated-art source confirmation (2026-10-16)

#### 25.7.1 First release package (owner-reported evidence)

- Build label: `public-test-1`; owner supplied `Packaging exit: 0`.
- Archive: `out/releases/NeonSiege-public-test-1-windows-x64-20261016-173939-444.zip`.
- Size: 17,975,821 bytes.
- SHA-256: `8DC5BE8B45E1B93F97BC3771BC0D9E9D3ADC02F0744C748C24E0FC024A0F5D40`.
- After being instructed to extract that exact archive to a new directory and
  launch its `Start-v2.cmd`, the owner reported "成功" (success).
- This is owner-reported package/extraction/launcher evidence, not an
  agent-run check. No numerical process exit code or new full playthrough
  was supplied for this extraction check; neither is invented here.
- The earlier second-computer completion in 25.1 belongs to the older
  distribution-test archive, not automatically to this release package.

#### 25.7.2 Source confirmation and official terms review

- The owner confirmed "本对话内生成的" in response to the source question
  for both `enemy_lancer.png` and `enemy_boss.png`: OpenAI built-in image
  generation in this project conversation. The exact model and generation
  dates are not established; 2026-10-16 is the confirmation/review date only.
- Codex consulted the OpenAI Terms of Use, effective January 1, 2026:
  https://openai.com/policies/terms-of-use/ and the service terms:
  https://openai.com/policies/service-terms/ . The Content section assigns
  OpenAI's rights, if any, in Output to the user, subject to applicable law;
  it also retains user responsibility for Content and Input rights and
  warns that outputs may not be unique. This supports distribution
  preparation subject to the applicable agreement, policies and law, not
  a guarantee of exclusivity, copyright protection or non-infringement.
- Codex checked itch.io's current AI-disclosure guidance:
  https://itch.io/docs/creators/quality-guidelines#ai-disclosure . The store
  draft now includes both textures in the generated-graphics disclosure.
- `assets/ASSET_SOURCES.md` records the confirmation and terms review.
  Historical source questions in sections 1–24 are retained unchanged and
  superseded on this specific point; they are not rewritten as past knowledge.
- Any reference-input permissions and final publication approval remain
  owner responsibilities. The source confirmation is not an unqualified
  rights-clearance statement. Code/text disclosure wording remains for
  owner review as separately recorded in the store draft.

#### 25.7.3 Repackaging boundary and this edit's scope

- The first release package predates this provenance update and still
  contains the previous `assets/ASSET_SOURCES.md`. Retain it as history.
  A new owner-run packaging batch is required, producing a new manifest
  and archive hash without overwriting the first package.
- No game rebuild is needed for these documentation-only edits. The new
  archive has not been created or validated; itch client launch,
  screenshots/cover, remaining owner reviews and publication are pending.
- Only `assets/ASSET_SOURCES.md`, `docs/itch-store-page-draft.md` and section
  25 of this document were modified under the owner's direct authorization.
  Sections 1–24, code, tests, scripts, launchers, notices, image/audio assets,
  executables and existing archives were not edited.
- Operations: document reads, authorized edits and read-back/hash checks.
  The official-source network review was performed by Codex in the preceding
  source-confirmation turn; it was not a cc operation. No build, test, game,
  packaging, Git, installation, upload, publication or memory write was
  performed by Codex for this documentation edit.

## 26. Application and window icon batch (2026-10-20)

**Status: Icon build passed owner-run automated and manual acceptance. Packaging guard synchronized; new packaging, archive validation, itch client validation and publication remain pending.** See 26.6.
The top preparation status remains a broad release gate, not an icon pass.

*Historical icon status (superseded by 26.6):* "Approved artwork exported and
icon integration saved; not yet reconfigured, built, tested or checked in the
game. Earlier gameplay and package acceptance does not validate this new
executable source revision."

### 26.1 Authorization and design

- The owner selected the built-in image-generation preview ("就用这个")
  and explicitly authorized saving the icon, Windows executable/window
  integration, necessary build configuration and related documentation.
- Keep gameplay, rulesets, content-version defaults, old artwork and all
  existing tests unchanged. CMake/build/test/game/Git/packaging/upload remain
  owner-run; Codex did not perform those operations.
- Artwork: one original cyan mechanical helmet, restrained magenta accents,
  dark opaque square background, no text. Requested 1024 square; actual
  generated image is 1254 square RGB. The actual file, not the requested
  size, is recorded. No further image generation or redesign was performed.

### 26.2 Saved integration

- `resources/app_icon/approved_icon_source.png`: exact project copy of the
  selected generated image; original retained. SHA-256
  `30709FB5B90F916386BB5FFB793F2F449E4E141330E3D392F6E83362FD1AF6C4`.
- `resources/app_icon/neon_siege.ico`: PNG-compressed frames at 16, 24, 32,
  48, 64, 128 and 256 px; SHA-256
  `EB2193E57D69B4D66572C130DE4E4B747C19A943B0488EE808209958FF70E018`.
- `resources/app_icon/window_icon.png`: 256 square, SHA-256
  `252D141B3386DFBDDDDF2A25BE286367AAA0F0980EFAC1204DC324C46A48090F`.
- `resources/app_icon/icon-sizes-preview.png`: native-size visual sheet,
  SHA-256 `B9A048EA4D1E40A48F398A4FB866F8BAC07CFB4ED867D878813EB9E7C35F37DB`.
- `resources/app_icon/README.md`: prompt, provenance, export details and
  acceptance limitations. `tools/export_app_icon.ps1` converts the selected
  master using built-in Windows System.Drawing; it is not an API generation
  fallback. It checks the source hash and refuses existing output files.
- `src/windows/AppIconResources.h` / `NeonSiege.rc`: stable resource ids,
  executable ICO and embedded window PNG; no external runtime icon file.
- `src/sdl/SdlAppIcon.h/.cpp`: Windows module resource lookup, bounded-size
  SDL memory stream, PNG decode, `SDL_SetWindowIcon`, temporary cleanup;
  non-Windows no-op. Resource/decode failure is a non-fatal warning.
- `src/GameApplication.cpp`: applies the icon after IMG_Init. No startup-mode,
  save-path, rendering/gameplay or native-cursor policy change.
- `CMakeLists.txt`: adds the helper only to NeonSiege, enables RC on Windows,
  adds resource lookup/dependency paths, and scopes existing application C++
  compile flags to CXX so they are not passed to the resource compiler.
- `assets/ASSET_SOURCES.md` and `docs/itch-store-page-draft.md`: icon origin,
  disclosure and pending release gate. No asset-catalog enum or test changed.
- This section and the pointer in 25.4 are the acceptance-record changes;
  sections 1–24 and the existing historical records remain unchanged.

### 26.3 Checks actually performed

- Saved source and derived assets were read back and hashed.
- The selected source and project copy have the same hash. Native-size
  previews were viewed; visor and helmet silhouette remain recognizable at
  16/32 px. This is visual asset review, not Windows runtime acceptance.
- ICO directory/header, seven sizes, payload offsets/lengths and embedded
  PNG signatures were inspected without executing a compiled program.
- Export script static parse: zero syntax errors. The script was run only
  to create the authorized image-format exports, not to build/test/package.
- Static source review covered call ordering, stream/surface ownership,
  integer size bounds, Windows gating, resource paths and C++/RC flag scope.
- No CMake configure, build, CTest, smoke executable, game, Git, installation,
  network, packaging, upload, publication or memory-write operation was
  performed in this implementation batch. System.Drawing asset conversion
  and read-only file/hash inspection are explicitly separate from tests.

### 26.4 Existing package and store-page boundary

- The second owner-created package was reported as
  `NeonSiege-public-test-1-windows-x64-20261016-175811-980.zip`,
  17,976,528 bytes, SHA-256
  `29546848BCB1224736E1AD6FF85922DED832BEB4D904B9E4B05659717FF665AA`.
  The owner reported successful extraction/launcher checking. No numerical
  game exit code or second-computer test was supplied for that package.
- Owner screenshots show that same file uploaded to the itch.io project,
  Windows only, No payments, In development; page preview was DRAFT.
  A battle screenshot cover and three screenshots were added. The owner
  deferred an additional Boss screenshot. These are owner/UI evidence, not
  an agent-performed upload or a public release.
- That archive/executable is the previous accepted icon-free build. It is
  not modified by this batch and remains available as rollback history.
- The old executable guard in `tools/package_release.ps1` is deliberately
  unchanged: size 2,742,272, SHA-256
  `BC1D86E4183BB3F67EB68453E72EAECD4C5683B10C76BD0901AA46EBA1F1EFB8`.
  Do not weaken that guard, guess a future hash, run packaging as if it had
  been updated, or claim the old archive contains the new icon.
- After owner acceptance, update the guard to the explicitly accepted new
  executable identity in a separate authorized step and create a new ZIP.
  Icons are embedded; the existing 27 runtime assets need no additions.

### 26.5 Pending owner acceptance

1. Reconfigure `out/build/x64-Publish` using the absolute project path.
2. Build Debug; run targeted Roguelite tests (9) and full CTest (63), using
   the established project-local TEMP/TMP procedure for the full regression.
3. Build Release; repeat targeted 9 and full 63. Existing passes are history,
   not a substitute for this revision. No new targets were registered.
4. Check the new Release executable in Explorer, the game window/title,
   taskbar and a newly created shortcut; use a fresh path if Windows shows a
   stale cached icon. Check both normal and explicit v2 startup. The console
   subsystem/window remains unchanged; it is not the game window icon.
5. Check for icon-load warnings, ordinary startup, gameplay and shutdown.
   SDL_SetWindowIcon has no success return, so a successful decode/helper
   return alone does not prove the OS displayed the icon.
6. Record accepted Release size/hash, synchronize the packaging guard,
   package/verify the new archive, then replace the DRAFT upload with it.
   itch client launch and explicit publication approval remain separate.

### 26.6 Final icon-batch acceptance and packaging-guard synchronization

Status: **Icon build passed owner-run automated and manual acceptance. Packaging guard synchronized; new packaging, archive validation, itch client validation and publication remain pending.**

Owner-run evidence for this icon revision (owner operations; not performed by
Claude Code or Codex):

| Step | Result |
| --- | --- |
| CMake configure | exit 0 |
| Debug build | exit 0 |
| Debug targeted | 9/9, 15.21 s, exit 0 |
| Debug full CTest | 63/63, 21.81 s, exit 0 |
| Release build | exit 0 |
| Release targeted | 9/9, 2.16 s, exit 0 |
| Release full CTest | 63/63, 8.94 s, exit 0 |

- The full-regression instructions temporarily set project-local TEMP/TMP and
  restored them in `finally`. The agent did not verify the environment.
- Manual checks reported by the owner: normal icons for the executable file,
  the default-launch window and the taskbar; a successful explicit content
  version 2 launch and trial; normal behaviour from a newly created shortcut.
- No numerical game-process exit code was supplied for the manual trial, and
  none is recorded. No warning-free build and no exhaustive gameplay or
  balance claim is made.

Accepted executable identity, re-read by the agent before editing:
`out/build/x64-Publish/Release/NeonSiege.exe`, 3,035,136 bytes, SHA-256
`95214D5C80AA4AD0A1C7E55D79D59CEBA6CB8055DC3387B24C3CF1F47D0710AF`.
Codex reported verifying the same identity read-only.

Packaging guard: `tools/package_release.ps1` changed only `$ExpectedExeSize`
(2742272 -> 3035136) and `$ExpectedExeSha256` (`BC1D86E4...1EFB8` ->
`95214D5C...10AF`). The accepted distribution-test ZIP identity, the 27
runtime-asset comparisons, the payload allowlist, the manifest,
CreateNew/no-overwrite, archive verification, failure handling and
build-label checks are unchanged. The icon is embedded in the executable, so
no runtime asset or payload file was added. The script was not executed.

Preserved history: the previously accepted Boss build
`out/distribution-tests/public-test-1-check-20261016-175905-649/NeonSiege.exe`
and every earlier executable, staging/check directory and archive remain in
place. The itch.io DRAFT upload is still
`NeonSiege-public-test-1-windows-x64-20261016-175811-980.zip` (SHA-256
`29546848BCB1224736E1AD6FF85922DED832BEB4D904B9E4B05659717FF665AA`). It does
not contain the icon build and has not been replaced.

Still pending: a new owner-run package from this executable, validation of
that archive, replacing the DRAFT upload with it, itch.io client validation
through `.itch.toml`, and explicit publication approval.

Operations for this update: read-only hashing of the executable and the five
edited files, a static PowerShell parse of the packaging script, and edits to
the authorised documents and the two script constants. No CMake, build, test,
game, Git, installation, network, packaging, upload, publication or
memory-write operation was performed by the agent.
