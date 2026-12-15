# Asset provenance

## Generated visual set

- Created: 2026-09-24
- Generator: OpenAI built-in image generation
- Purpose: original production artwork for the Neon Siege project
- Style: high-contrast pixel art, neon outer-space setting
- Post-processing: no external stock-art library; transparent padding is
  cropped at runtime by the game loader

The set contains one player, two enemy archetypes, two projectile sprites,
three map backgrounds, and one obstacle strip for each map palette.

The earlier multi-character and multi-map concept boards were used only for
visual review and are not included in the runtime asset directory.

Before any commercial distribution, retain this provenance record and verify
the distribution terms that apply to the image-generation service and the
storefront where the game will be published.

## Content version 2 enemy textures (added after the original set)

These two textures were added for the content version 2 encounters. They are
not part of the 2026-09-24 set above. Facts that are not recorded below are
pending owner confirmation and must not be filled in by guesswork. No image
was modified when this record was written.

| Runtime path | Size | Pixels | SHA-256 |
| --- | --- | --- | --- |
| `textures/entities/enemy_lancer.png` | 820,396 bytes | 1254 x 1254 | `6FBB604A79993745CF8610854F944A8FEAB088CA42DC8B90942E7193E6B2159B` |
| `textures/entities/enemy_boss.png` | 1,573,673 bytes | 1254 x 1254, RGBA | `31C4864A3258E422365CBE8C5A07C0C8E17BE3F957FFF6928BCA7DE3EABBC733` |

`enemy_lancer.png` (Lancer elite):

- Source: OpenAI built-in image generation in the owner's project
  conversation, confirmed by the owner on 2026-10-16 ("本对话内生成的").
- Exact generating model and generation date: not established; the
  confirmation date is not the generation date.
- Terms review: see the shared review below.

`enemy_boss.png` (Bastion Boss):

- Owner handoff: generated with the built-in image tool; the original output
  is retained by the owner.
- Art brief: front-facing, pixel-shaded fortress mech with ivory and charcoal
  armour, crimson panels, mechanical fists, shoulder launchers, an orange-red
  chest reactor and a transparent background.
- Source: OpenAI built-in image generation in the same project conversation,
  confirmed by the owner on 2026-10-16. This supersedes the service-identity
  question recorded historically in acceptance section 24.4.
- Exact generating model and generation date: not established; do not infer
  them from the confirmation date or file timestamps.
- Terms review: see the shared review below.

### Generated-art terms review (2026-10-16)

Codex reviewed OpenAI's current Terms of Use, effective January 1, 2026:
https://openai.com/policies/terms-of-use/
The Content section assigns OpenAI's rights, if any, in Output to the user,
to the extent permitted by applicable law. It also makes the user responsible
for Content and the rights needed for Input, and explains that outputs may
not be unique. The service terms were also consulted:
https://openai.com/policies/service-terms/

This supports proceeding with generated-art game-distribution preparation,
subject to the applicable agreement, policies and law. It is not a guarantee
of copyright protection, exclusivity, non-infringement or clearance of any
third-party reference material. The owner must retain the generation record
and review any supplied reference inputs; this record does not invent an
input-rights confirmation or assert that every legal risk has been cleared.

The same output-rights review is relevant to the original OpenAI-generated
visual set recorded above. Lancer and Boss provenance is now owner-confirmed;
their exact model and generation dates remain unspecified, not guessed.
itch.io's current quality guidelines ask creators to disclose generative-AI
materials through AI Disclosure:
https://itch.io/docs/creators/quality-guidelines#ai-disclosure
Disclose the generated graphics, including both textures. Public release
still requires the owner's approval; source confirmation alone is not it.

## Application icon (approved 2026-10-20; icon build accepted)

- Source: built-in OpenAI image generation in this project conversation;
  the owner selected the cyan/magenta mechanical helmet preview and
  authorized application/window icon integration on 2026-10-20.
- Master: `resources/app_icon/approved_icon_source.png` (project-root
  relative, not a new runtime texture slot), 1254 x 1254 RGB, 1,333,295 bytes.
- Master SHA-256:
  `30709FB5B90F916386BB5FFB793F2F449E4E141330E3D392F6E83362FD1AF6C4`.
- Exact model identity: not supplied. The original generated output is
  preserved; the project master is a byte-identical copy.
- Derivatives: seven-size `neon_siege.ico`, 256 px `window_icon.png` and a
  native-size inspection sheet in `resources/app_icon/`. Only size/format
  conversion was applied, using Windows System.Drawing; no repainting,
  cropping, third-party stock art or new image-generation call.
- Full generation prompt, export hashes and integration notes are retained
  in `resources/app_icon/README.md`; conversion source is
  `tools/export_app_icon.ps1`.
- The icon is embedded into the Windows executable at build time and is
  separate from the 27 existing runtime assets. Original sprites and audio
  are unchanged. The icon is not a screenshot or a replacement store cover.
- Disclose this as generated graphics. The output-rights caveats in the
  generated-art terms review above still apply; no new legal clearance is
  asserted. No new terms review was performed for this export-only batch.
- Status: the icon build passed owner-run automated and manual acceptance
  (executable 3,035,136 bytes, SHA-256
  `95214D5C80AA4AD0A1C7E55D79D59CEBA6CB8055DC3387B24C3CF1F47D0710AF`).
  The packaging guard is synchronized; new packaging, archive validation,
  itch client validation and publication remain pending. See
  `docs/roguelite_phase2_acceptance.md` section 26.6.

## Neon Siege original synthesized sound set

All fourteen runtime sound effects are original works authored by this
repository. They are not downloaded material: every sample is computed by
`tools/generate_audio_assets.py`, which lives in this repository and uses only
the Python standard library. The generator is deterministic, so the committed
WAV files can be reproduced byte for byte:

```powershell
python tools/generate_audio_assets.py --check   # byte-compare with the tree
```

- Created: 2026-09-27
- UI/system replacement completed: 2026-09-29
- Author: Neon Siege project (original work produced for this project)
- License: same terms as the project source; the project owns the copyright
- Commercial use allowed: yes (the generating tool is part of the project)
- Redistribution in a public source repository: yes
  (`assets/audio/` is committed; there is no third-party material in these
  fourteen files)
- Attribution required: no
- Third-party samples, stock libraries, loops or presets used: none
- Service terms to satisfy: none, because no generative audio service and no
  sample pack was used
- Processing: synthesized from scratch; the only operations applied are the
  ones performed inside the generator - additive and subtractive synthesis,
  one-pole low/high-pass and band-pass filtering, `tanh` soft clipping,
  deterministic pseudo-random noise, amplitude envelopes, equal-power stereo
  placement, per-sound peak normalization with deliberate headroom, a tail decay
  curve and a 12 ms fade-out. No resampling, no external editing software, no
  third-party plug-in.

| Runtime path | Generator function | Intended event | Duration | Peak | Format |
| --- | --- | --- | --- | --- | --- |
| `audio/ui/select.wav` | `render_select` | move between menu choices | 0.120 s | 58.7% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/ui/confirm.wav` | `render_confirm` | accept the highlighted choice | 0.260 s | 51.9% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/ui/back.wav` | `render_back` | return from tutorial / settings / results | 0.280 s | 57.4% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/player_shot.wav` | `render_player_shot` | player actually fires a bullet | 0.160 s | 74.1% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/enemy_shot.wav` | `render_enemy_shot` | shooter enemy actually fires | 0.300 s | 69.3% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/projectile_hit.wav` | `render_projectile_hit` | projectile hits enemy or obstacle | 0.150 s | 65.9% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/player_damaged.wav` | `render_player_damaged` | player actually loses health | 0.440 s | 79.4% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/enemy_died.wav` | `render_enemy_died` | enemy health reaches zero | 0.620 s | 75.0% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/reload_start.wav` | `render_reload_start` | manual or automatic reload actually starts | 0.220 s | 70.6% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/combat/reload_complete.wav` | `render_reload_complete` | reload has truly completed | 0.160 s | 74.5% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/system/wave_start.wav` | `render_wave_start` | a new wave formally begins | 1.050 s | 79.4% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/system/upgrade_selected.wav` | `render_upgrade_selected` | upgrade choice is applied | 0.780 s | 74.9% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/system/victory.wav` | `render_victory` | final victory state is reached | 2.550 s | 87.0% FS | 44.1 kHz, 16-bit, stereo PCM |
| `audio/system/game_over.wav` | `render_game_over` | player defeated, run ends | 2.600 s | 79.4% FS | 44.1 kHz, 16-bit, stereo PCM |

Sound design separation, measured by `tools/audio_verify.py --spectrum`
(share of spectral energy per octave band, so the seven combat sounds are
objectively different before the listening pass):

| Sound | Dominant band | Character |
| --- | --- | --- |
| `player_shot` | 0.5-2 kHz (70%) | bright, glassy, very fast decay |
| `projectile_hit` | 125-250 Hz + 2-4 kHz | broadband spark crack with a metallic ping |
| `enemy_shot` | 125-500 Hz (54%) | dark detuned saw with a soft attack |
| `player_damaged` | 250-500 Hz (69%) | two-beat alarm glide, slow decay |
| `enemy_died` | <125 Hz (54%) | burst, tumbling fall and metal debris |
| `reload_start` | 250 Hz-1 kHz (84%) | descending release mechanism and energy vent |
| `reload_complete` | 0.5-2 kHz (51%) | magazine seat, bright bolt lock and ready tick |

Specifications were checked with:

```powershell
python tools/audio_verify.py            # format, head, tail, peak, clipping
python tools/audio_contact_sheet.py     # level envelope and band balance
```

## Third-party UI replacement record

Earlier working-tree versions of `select.wav`, `confirm.wav`,
`upgrade_selected.wav` and `victory.wav` came from a third-party UI pack whose
terms did not permit redistribution of the original files in a public source
repository. On 2026-09-29, all four files were replaced completely by the
project-owned generator functions listed above.

The replacement functions synthesize every sample from oscillators,
deterministic noise, filters and envelopes. They do not open, sample, transform
or otherwise derive audio data from the former files. The third-party audio
bytes are no longer present under `assets/audio/` and are not required to build,
test or package the game. This resolves the previously recorded public-source
redistribution blocker for the runtime audio set.

## Registration rules for future audio

Future audio files must record their runtime path, original filename, author or
generating service, source page, license, commercial-use permission, whether
they may be redistributed in a public source repository, attribution
requirement, download or generation date, and every edit, mix, resample, fade
or rename that was applied. Do not treat "free download" as proof of
commercial-use permission, and do not treat "commercial use allowed" as proof
of public-source-repository redistribution permission.
