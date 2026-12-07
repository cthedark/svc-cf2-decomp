# Picture shaders

RetroArch GLSL shaders that cf2 can run on the game picture (menu: **Shader**;
`--shader NAME`; docs/playing.md, "Shaders"). Each file is unchanged from
<https://github.com/libretro/glsl-shaders>, commit
`a35069864b4bf30f8c8e740d57206543fb7e745e` (2026-11-12). Only shaders under a
permissive licence or in the public domain are bundled; each file's licence is in
its header.

| File | Look | Author | Licence | Upstream path | SHA-256 |
|---|---|---|---|---|---|
| `crt-hyllian.glsl` | CRT: beam-shaped scanlines, phosphor mask | Hyllian | MIT (header) | `crt/shaders/hyllian/crt-hyllian.glsl` | `466c1d88ceda53d77518b9f47e535e074e221aaa6c3513ccb9d68dcd06bc25b1` |
| `crt-lottes.glsl` | CRT: curved screen, shadow mask, bloom | Timothy Lottes | Public domain | `crt/shaders/crt-lottes.glsl` | `699a947fc2744eb7e2dc4adb2c08a8b74e31685baa77cbc1face9593106b57ef` |
| `lcd3x.glsl` | LCD: RGB subpixels and pixel grid | Gigaherz | Public domain | `handheld/shaders/lcd3x.glsl` | `1ca0fb49b35fe3415b0eeb78518e5042a87f8b26f0ae76bf7b99fd56a5c7762e` |
| `dot.glsl` | Handheld LCD: round, softly lit dots | Themaister | Public domain | `handheld/shaders/dot.glsl` | `d7b922663e5c74b50275407fd98acdce8bc7f0496cd854b38d3826678a0ecb48` |
| `scanlines-sine-abs.glsl` | Plain scanlines | RiskyJumps | Public domain | `scanlines/shaders/scanlines-sine-abs.glsl` | `24519971c7cd1181012487f1b81e087db15519c8b8784fb4c07e641c94deb4ed` |

Every one is a single pass with nearest-neighbour sampling, which is cf2's default
for a `.glsl` file (upstream's one-pass `.glslp` presets for them say the same).

## Adding shaders

Players can put more single-pass RetroArch GLSL shaders (`.glsl`, or a `.glslp`
preset with `shaders = 1`) in `<home>/shaders/`; `cf2 --paths` shows `<home>`. A
shader there hides a bundled one of the same name. Multi-pass presets and slang
(`.slang`, Vulkan) shaders are not supported.

Many upstream shaders are GPL-licensed. They work in cf2 when a player adds them,
but this project bundles only MIT, BSD-style or public-domain ones so the cf2
packages stay under permissive licences.
