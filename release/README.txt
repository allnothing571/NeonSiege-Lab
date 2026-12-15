霓虹防线 Neon Siege — 免费公开测试版 / Free public test build
===================================================================

[中文]

这是什么
- 免费的公开测试版，仅支持 64 位 Windows（x64）。
- 本测试版提供的是“第 2 版 roguelite 内容”（content version 2）：十波战斗、
  三张随机地图、波次间的升级卡牌选择，以及最终 Boss 遭遇战。
- 平衡性仍在调整，可能存在问题。本说明不保证适用于所有电脑。

开始游戏
1. 先把整个压缩包解压到一个文件夹（不要在压缩包里直接运行）。
2. 双击 Start-v2.cmd 开始第 2 版内容。
   - 直接双击 NeonSiege.exe 会进入较早的第 1 版内容，这是有意保留的默认行为。
   - 通过 itch.io 桌面客户端启动时，压缩包根目录的 .itch.toml 会传入第 2 版参数；
     该客户端启动方式尚未经过实际测试。
3. 游戏运行时会同时出现一个控制台窗口，这是正常的；关闭它也会关闭游戏。

运行需求
- 64 位 Windows。目前只在开发者的电脑和另一台 Windows 电脑上完成过测试，
  其他系统版本与硬件配置尚未验证。
- 需要 Microsoft Visual C++ x64 运行库（Visual Studio 2015–2022 可再发行组件包）。
  如果启动时提示缺少 VCRUNTIME140.dll、VCRUNTIME140_1.dll 或 MSVCP140.dll，
  请从 Microsoft 官方页面安装最新受支持的 x64 版本：
  https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist
  不需要安装 Visual Studio。本游戏不附带、也不要求复制 Windows 系统目录中的 DLL。
- 未签名的 .exe 可能触发 Windows SmartScreen 提示。

操作
- WASD：移动
- 鼠标：瞄准；按住鼠标左键：射击
- R：游戏中换弹；在失败、胜利或 Boss 部署失败画面中，R 重新开始本局
- Esc：游戏中暂停/继续；在结束画面中返回主菜单
- 暂停时按 Enter：返回主菜单
- 菜单与选卡：方向键或 WASD 选择，Enter 确认；也可以用鼠标点击

设置与存档
- 设置（语言、窗口大小、窗口模式、主音量、音效音量）和最高分保存在
  当前用户的“漫游应用数据”(%APPDATA%) 下、由游戏创建的 NeonSiege 文件夹中，
  文件名为 settings.txt 和 high_score.txt。游戏文件夹本身不保存个人数据。
- 卸载：删除游戏文件夹；如需同时清除设置和最高分，再删除上述 NeonSiege 数据文件夹。

字体
- 游戏不附带字体，会依次尝试使用 Windows 自带的微软雅黑、黑体、宋体和 Arial。
- 默认界面语言为中文。若系统缺少中文字体，中文可能显示异常，可在“设置”中切换为英文。
  非中文 Windows 上的显示效果尚未验证。

光敏提示
- 游戏包含快速闪烁的红色效果（Boss 狂暴时）、明亮的冲击波和大量发光弹幕。
  若您对闪光敏感，请谨慎游玩。

已知限制
- 测试版：平衡尚未定稿，内容和数值可能变化。
- 仅支持 Windows x64；仅单人游戏，没有联网功能。
- 运行时会显示控制台窗口；可执行文件未签名。
- 本游戏不提供反作弊保护，也没有成就系统。

反馈
- 请在 itch.io 项目页面的评论区反馈问题和建议（项目页面发布后可用）。

第三方组件与素材
- 第三方软件许可与声明见 THIRD_PARTY_NOTICES.txt。
- 美术与音效来源见 assets/ASSET_SOURCES.md。
- 部分美术素材使用生成式 AI 制作；音效由项目内的代码算法合成（未使用 AI 音频服务）。


[English]

What this is
- A free public test build for 64-bit Windows (x64) only.
- It plays roguelite content version 2: ten waves, three randomly chosen maps,
  upgrade card choices between waves, and a final boss encounter.
- Balance is still being tuned and issues may remain. No guarantee is made
  that it runs on every PC.

Starting the game
1. Extract the whole archive into a folder first (do not run it from inside the ZIP).
2. Double-click Start-v2.cmd to play content version 2.
   - Double-clicking NeonSiege.exe directly starts the older content version 1.
     That default is kept on purpose.
   - When launched from the itch.io desktop app, the .itch.toml file in the
     archive root passes the version 2 argument. This app launch path has not
     been tested yet.
3. A console window opens next to the game. That is expected; closing it also
   closes the game.

Requirements
- 64-bit Windows. Testing so far covers the developer's PC and one other
  Windows PC; other Windows versions and hardware are not verified.
- The Microsoft Visual C++ x64 runtime (Visual Studio 2015-2022
  Redistributable). If Windows reports a missing VCRUNTIME140.dll,
  VCRUNTIME140_1.dll or MSVCP140.dll, install the latest supported x64
  version from Microsoft's official page:
  https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist
  Visual Studio itself is not required. The game does not ship, and you should
  not copy, DLLs from the Windows system folders.
- The executable is not code-signed, so Windows SmartScreen may warn you.

Controls
- WASD: move
- Mouse: aim; hold left mouse button: fire
- R: reload during play; on the defeat, victory or boss-placement-failure
  screen, R restarts the run
- Esc: pause/resume during play; return to the main menu from an end screen
- Enter while paused: return to the main menu
- Menus and card choices: arrow keys or WASD to select, Enter to confirm;
  mouse clicks also work

Settings and saved data
- Settings (language, window size, window mode, master volume, effects volume)
  and the high score are stored in a NeonSiege folder that the game creates
  under your Roaming application data (%APPDATA%), as settings.txt and
  high_score.txt. Nothing personal is stored in the game folder itself.
- To uninstall, delete the game folder. To also remove settings and the high
  score, delete that NeonSiege data folder.

Fonts
- No font is bundled. The game tries the Windows fonts Microsoft YaHei, SimHei,
  SimSun and Arial, in that order.
- The default interface language is Chinese. If Chinese fonts are missing,
  Chinese text may not display correctly; switch to English in Settings.
  Behaviour on non-Chinese Windows installations has not been verified.

Photosensitivity warning
- The game contains rapidly flashing red effects (when the boss enrages),
  bright shockwaves and many glowing projectiles. Play with care if you are
  sensitive to flashing light.

Known limitations
- Test build: balance is not final; content and numbers may change.
- Windows x64 only; single-player only; no online features.
- A console window is shown; the executable is unsigned.
- There is no anti-cheat protection and no achievement system.

Feedback
- Please leave bug reports and suggestions in the comments on the itch.io
  project page (available once the page is published).

Third-party software and assets
- Third-party licences and notices: THIRD_PARTY_NOTICES.txt.
- Artwork and sound provenance: assets/ASSET_SOURCES.md.
- Some artwork was made with generative AI. The sound effects are synthesized
  algorithmically by code in this project; no AI audio service was used.
