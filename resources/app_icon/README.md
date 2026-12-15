# Neon Siege application icon

Status: Icon build passed owner-run automated and manual acceptance. Packaging guard synchronized; new packaging, archive validation, itch client validation and publication remain pending.
See `docs/roguelite_phase2_acceptance.md` section 26.6.

Accepted executable (owner-run Debug/Release builds, targeted 9/9 and full
63/63 CTest in both configurations; owner-reported Explorer, window, taskbar,
explicit v2 launch and new-shortcut checks): `out/build/x64-Publish/Release/NeonSiege.exe`,
3,035,136 bytes, SHA-256
`95214D5C80AA4AD0A1C7E55D79D59CEBA6CB8055DC3387B24C3CF1F47D0710AF`.

*Historical status (superseded):* "Approved artwork exported and wired into
source; not yet configured, built or runtime-verified."

## Files and integration

- `approved_icon_source.png`: byte-for-byte copy of the artwork selected by
  the owner in the project conversation on 2026-10-20. Actual output is
  1254 x 1254 RGB (the prompt requested 1024 x 1024). Its SHA-256 is
  `30709FB5B90F916386BB5FFB793F2F449E4E141330E3D392F6E83362FD1AF6C4`.
- `neon_siege.ico`: 16, 24, 32, 48, 64, 128 and 256 px frames, PNG-compressed
  in a standard ICO directory. This targets modern Windows (Vista+ format).
- `window_icon.png`: 256 x 256 version of the same image, embedded as RCDATA
  and decoded through the already linked SDL_image PNG support.
- `icon-sizes-preview.png`: native-size inspection sheet, not gameplay imagery.
- `../../tools/export_app_icon.ps1`: reproducible Windows System.Drawing
  conversion, not an image-generation API call. It refuses existing outputs.
  No cropping, redesign, text, transparency removal or color edits are applied;
  only resampling and format/container conversion.

`src/windows/NeonSiege.rc` embeds both the ICO and window PNG directly in the
NeonSiege executable. Resource lookup paths are supplied by CMake. The SDL
window icon is applied after IMG_Init; the temporary surface and stream are
freed, while the module owns the resource bytes. Failures warn and continue.
Non-Windows builds keep their existing behavior. No runtime asset/catalog slot,
dependency, test target, console-subsystem change or gameplay change is added.

The 27 existing runtime assets and their catalog remain untouched. Neither
the master image nor this directory needs shipping alongside the executable.
The application now requires a new owner-built and accepted executable; do
not reuse the old frozen executable hash or silently bypass its packaging guard.

Exported file SHA-256:

| File | SHA-256 |
| --- | --- |
| `neon_siege.ico` | `EB2193E57D69B4D66572C130DE4E4B747C19A943B0488EE808209958FF70E018` |
| `window_icon.png` | `252D141B3386DFBDDDDF2A25BE286367AAA0F0980EFAC1204DC324C46A48090F` |
| `icon-sizes-preview.png` | `B9A048EA4D1E40A48F398A4FB866F8BAC07CFB4ED867D878813EB9E7C35F37DB` |

Static asset checks: the ICO directory contains exactly the seven listed
sizes; each entry's offset, byte length and PNG signature were inspected.
The native-size sheet was visually inspected: the cyan visor and dark helmet
silhouette remain identifiable at 16/32 px. Explorer, window, taskbar
and new-shortcut icons were later reported normal by the owner (section 26.6);
the agent did not check them. Windows may cache
old executable icons; use a fresh accepted package path when comparing builds.

## Provenance

Generated using the built-in image generation tool in this project
conversation and selected by the owner. The model identity is not supplied.
The original generated output is retained in addition to the project copy.
See `../../assets/ASSET_SOURCES.md` for the output-rights caveats and disclosure.
The icon is generated artwork, not a screenshot or a change to in-game sprites.

## Generation prompt (verbatim)

Create exactly ONE square game application icon preview for an original indie Windows arena shooter called Neon Siege. Target canvas 1024x1024. No text of any kind. Use case: logo-brand, raster pixel-art game icon. Full opaque very dark midnight navy background. One original, front-facing, symmetrical futuristic mechanical soldier helmet, cropped at the neck with just a small broad armored collar. The helmet is the sole dominant subject, centered and occupying about 78 percent of the canvas width and height with comfortable outer padding. Thick readable silhouette, angular cyan and ice-blue armor planes, dark navy inset panels, one vivid horizontal cyan-white visor, a strong simple central brow and compact angular jaw. Add restrained neon magenta rim accents at the temples and lower sides, not an entire overpowering pink halo. A few bright pale cyan highlights, near-black outlines, sharply stepped pixel-art edges and coherent large pixel clusters. Style should harmonize with a dark neon sci-fi top-down pixel-art shooter, but simplify aggressively for recognition at 32px and 16px. Flat emblem-like composition, not a photoreal 3D render. The helmet should look determined and protective, not a skull, animal, cute robot or horror monster. Original generic design, not a character from an existing franchise. Keep cyan dominant, magenta secondary. Very faint local glow only, no particles or busy background. No lettering, no initials, no numbers, no logos, no watermark, no decorative frame, no weapons, no full body, no extra characters, no mockup, no comparison panel or alternate size samples. Produce only the single clean icon image; this is preview artwork, not a screenshot of the actual game.
