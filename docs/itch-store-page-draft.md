# itch.io store page draft — Neon Siege public test

Status: **DRAFT, not published.** Nothing here has been entered on itch.io.
The owner decides the final text and publishes it only after the
release gates at the end of this file are cleared. Codex checked the official
itch.io creator quality guidelines on 2026-10-16
(https://itch.io/docs/creators/quality-guidelines), including AI Disclosure.
This source check does not certify the finished page or replace the owner's
review before publication.

## Project settings (proposed)

| Field | Proposed value | Note |
| --- | --- | --- |
| Kind of project | Downloadable game | |
| Pricing | Free (no payments, no donation prompt decided yet) | owner to confirm donation setting |
| Release status | Prototype / public test | not "Released"; no 1.0 |
| Platforms | Windows (64-bit) only | no macOS, Linux, web or mobile build |
| Upload | one ZIP from `tools/package_release.ps1`, marked Windows | first package tested by owner; updated provenance requires a new package |
| Languages | Chinese (Simplified), English | in-game; default Chinese, switchable in Settings |
| Inputs | Keyboard, mouse | no controller support claimed |
| Multiplayer | none (single-player) | |
| Accessibility | none claimed | see flashing warning |
| Genre/tags (suggested) | Shooter, Roguelite, Top-down, Pixel art, Arcade | owner to choose |
| Community | Comments enabled (the feedback channel) | no email or external URL published |

## Short description (tagline)

- EN: A top-down neon arena shooter: survive ten waves, pick upgrades, and beat the Bastion.
- 中文：俯视角霓虹竞技场射击——撑过十波攻势，挑选升级，击败堡垒 Boss。

## Long description — English

Neon Siege is a top-down arena shooter in a neon outer-space setting. This is
a free public test build for Windows (64-bit).

- Fight through ten waves on one of three randomly chosen maps.
- Pick a core after wave 1, and a strengthening after waves 2, 3, 4, 6, 7
  and 8. Waves 5 and 9 offer no choice.
- Face the Lancer elite and, in the final wave, the Bastion boss with its ram
  charges and expanding nova ring.
- Move with WASD, aim with the mouse, hold the left mouse button to fire,
  press R to reload.
- Interface in Chinese and English.

This is a test build: balance is still being tuned and things may change.
Please report problems and suggestions in the comments below.

How to play: download the ZIP, extract the whole archive, then double-click
`Start-v2.cmd`. Launching through the itch.io app uses the included
`.itch.toml`. Requires the Microsoft Visual C++ x64 runtime; see README.txt.

Known limitations: Windows x64 only; a console window opens with the game;
the executable is not code-signed, so SmartScreen may warn; no font is
bundled (the game uses Windows fonts, and display on non-Chinese Windows is
unverified); no anti-cheat, achievements or online features.

Photosensitivity warning: rapidly flashing red effects, bright shockwaves and
many glowing projectiles.

## Long description — 中文

霓虹防线（Neon Siege）是一款霓虹太空风格的俯视角竞技场射击游戏。
这是面向 64 位 Windows 的免费公开测试版。

- 在三张随机地图之一上迎战十波敌人。
- 第 1 波后选择核心；第 2、3、4、6、7、8 波后选择强化。第 5、9 波后没有选择。
- 迎战枪骑精英，并在最后一波挑战拥有冲撞与扩散冲击环的堡垒 Boss。
- WASD 移动，鼠标瞄准，按住左键射击，R 换弹。
- 界面支持中文和英文。

这是测试版：平衡仍在调整，内容可能变化。欢迎在下方评论区反馈问题和建议。

游玩方法：下载 ZIP，完整解压后双击 `Start-v2.cmd`。通过 itch.io 客户端启动时使用
包内的 `.itch.toml`。需要 Microsoft Visual C++ x64 运行库，详见 README.txt。

已知限制：仅支持 Windows x64；运行时会显示控制台窗口；可执行文件未签名，
可能出现 SmartScreen 提示；不附带字体（使用 Windows 系统字体，非中文 Windows
上的显示效果未验证）；没有反作弊、成就或联网功能。

光敏提示：包含快速闪烁的红色效果、明亮的冲击波和大量发光弹幕。

> Wording check before publishing: the in-game Chinese names for the Lancer
> and the Bastion should be copied from the game's own text tables rather than
> from this draft.

## Generative AI disclosure (draft)

itch.io asks creators to disclose generative AI use. Proposed answers, based
on the project records:

- **Graphics: yes.** The original visual set (player, chaser, shooter,
  projectiles, three map backgrounds and obstacle strips) is recorded in
  `assets/ASSET_SOURCES.md` as made with OpenAI built-in image generation.
  On 2026-10-16 the owner also confirmed that both the Lancer and Bastion
  textures were generated in the same project conversation with OpenAI's
  built-in image generation. Include both in the generated-graphics disclosure.
  The exact model and generation dates are not established.
  The owner also selected an OpenAI-generated application icon on 2026-10-20.
  The icon build has passed owner-run acceptance, but it is not in the
  currently uploaded `175811-980` package. Include it in the graphics
  disclosure when a new verified package with the icon build replaces that
  upload; see acceptance section 26.6.
- **Code: yes, AI-assisted.** Source code was written and revised with AI
  coding assistants under the owner's direction and review. The owner should
  confirm the exact wording.
- **Text: owner to answer.** In-game text and this page were drafted with AI
  assistance where applicable; the owner should state what was actually used.
- **Sound: no generative AI.** All 14 sound effects are synthesized
  algorithmically by the project's own script
  (`tools/generate_audio_assets.py`); no AI audio service and no sample pack
  was used. Procedural synthesis is not generative AI audio.
- No music is included.

## Screenshots and cover checklist (not yet captured)

Capture from the packaged build, launched with content version 2:

- [ ] Cover image (itch.io recommends 630 x 500; owner to confirm current
      size guidance) showing the player and a v2 enemy
- [ ] Main menu
- [ ] Combat on each map: Crossfire, Split Corridors, Broken District
- [ ] Core selection screen (after wave 1) and a strengthening selection
      screen
- [ ] Lancer elite in combat
- [ ] Bastion boss encounter, including the nova ring
- [ ] Victory or defeat screen
- [ ] English interface (at least one screenshot)
- [ ] Chinese interface (at least one screenshot)
- [ ] Check that no screenshot shows personal data: Windows user name, file
      paths, %APPDATA% folders, taskbar or desktop contents
- [ ] Optional short gameplay GIF/video; avoid fast flashing in thumbnails

## Release progress and remaining gates

- [x] Owner ran the first `public-test-1` packaging batch (exit 0) and
      supplied its size and SHA-256. See acceptance section 25.7 for identity.
- [x] Owner reported successful extraction and launcher validation of that
      exact first package. No process exit code or full playthrough was
      supplied for this check.
- [x] Owner confirmed Lancer and Boss generation source; Codex reviewed the
      current OpenAI output-rights terms and itch.io AI-disclosure guidance.
- [ ] Repackage after the provenance-document update, record the new ZIP
      identity and verify that new package. Keep the first package as history;
      its successful launch does not validate the revised archive.
- [x] Application-icon build accepted by the owner (Debug/Release 9/9 and
      63/63; Explorer, window, taskbar, v2 launch and shortcut checks) and
      the packaging guard synchronized to executable SHA-256
      `95214D5C...10AF` (acceptance section 26.6).
- [ ] Package that executable with `tools/package_release.ps1`, validate the
      new archive, then replace the old draft upload with it. Do not publish
      on the assumption that the current `175811-980` ZIP contains the icon.
- [ ] Install and launch through the itch.io desktop app to validate
      `.itch.toml` (not tested yet).
- [ ] Owner reviews the generated-art terms record and any rights needed for
      reference inputs. Source confirmation and output assignment do not
      guarantee exclusivity, copyright protection or non-infringement.
- [ ] Owner reviews `release/THIRD_PARTY_NOTICES.txt`.
- [ ] Owner decides whether the developer name in the save-data folder path
      is acceptable to ship (the README describes the path generically).
- [ ] Screenshots and cover captured per the checklist.
- [ ] Owner records the source revision that produced the frozen executable.
- [ ] Explicit owner approval to publish.
