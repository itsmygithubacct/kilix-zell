# Third-party notices

## d3 (game-room gamer) artwork

d3's sprite atlas (`assets/v0.1.1/gamer.png`) was generated with the built-in
image generation tool, then background-cleaned and aligned into sprite cells
with Python/PIL. The prompt is recorded under `gamer.png` in
`assets/v0.1.1/os-art-prompts.json`.

`kilix-zell` is MIT licensed. See [LICENSE](LICENSE).

The bronze shield on the desktop character uses the flame-cat silhouette from the Kilix notification icon. The equipment sprite is registered to the original cast and walk poses by the desktop art compiler.

## NeuroTerm

The Command Center uses Kilix NeuroTerm and its bundled libvterm under the
MIT license. Runtime packages include both notices in the licenses directory.

## Shellda sprites

`SPR_EN_WIZARD` in `src/sprites.c` is copied from Shellda's
`src/generated_sprites.h`.

Shellda is MIT licensed:

```text
Copyright (c) 2026 shellda contributors
```

The permission notice is the standard MIT notice in Shellda's `LICENSE`.
That frame was cropped from the Gemini-generated sheet
`enemies_gemini_sheet.png`. The bytes are stored with the alpha in the
high byte. Every copied wizard pixel is fully transparent or fully opaque.

Kilix's eight walk frames are cropped from Kilix Land
`assets/graphics/casts/legend-player.png` (the same bytes as that game's
`assets/graphics/kilix.png`). The cells are columns 0 and 4 of rows 0, 2,
4, and 6, which is the pair Kilix Land alternates while walking. Kilix
Land is MIT licensed:

```text
Copyright (c) 2026 itsmygithubacct
```

Magenta left on the wizard's outline by the sheet key is dropped when that
frame is copied. The hero frames are not a byte copy of Shellda's Clink sheet.

`TILE_STONE`, `TILE_WALL`, `TILE_DARK`, and `TILE_STAIRS` in `src/room.c`
are Shellda's `SPR_TILE_STONE`, `SPR_TILE_ROCK_WALL`, `SPR_TILE_DARK`, and
`SPR_TILE_STAIRS_UP`. Those are the tiles Shellda uses for the starting cave.
`HEART` is Shellda's `SPR_DROP_HEART`. A full heart is that sprite. An
empty heart is the same sprite drawn lighter.

## Legend of Kilix campfire

`CAMPFIRE` in `src/room.c` is one cell of Legend of Kilix
`assets/graphics/effects/vfx.png` (column 4, row 1).

Legend of Kilix is MIT licensed:

```text
Copyright (c) 2026 itsmygithubacct
```

The fires are that sprite, placed on fixed floor cells. Three more frames
mirror its flame and slide its sparks so the fire flickers. The log ring
is the same pixels in every frame. They are not a redraw of the sheet.

The module does not need the Shellda checkout at build time or at run time.

## Libraries

The build links sibling checkouts by path. They are not copied into this
repository. `MODULES` overrides the default `../../kilix-modules`.

| Library | Role |
| --- | --- |
| `kitty-framebuffer` | Alternate-screen RGBA frame in the current pane |
| `kitty_keyboard` (inside `kitty-input`) | Key state and typed text |
| `soft-raster` | Black frame, scaled sprites, and menu text |

Each library keeps its own MIT notice.

`zell-neuronte`, the optional build, links the canvas of `neuronte-sdk` in
place of soft-raster: one source file of that module,
`src/neuronte_sdk_canvas.c`, compiled into the program. It is MIT licensed
and is not copied into this repository. That file is adapted from
soft-raster (its pixel buffer, clear, flat fill, RGBA packing and PPM
writer, kept to the same arithmetic) and carries soft-raster's copyright
lines and MIT notice in full. The runtime archive carries both licences, as
`licenses/neuronte-sdk` and `licenses/soft-raster`. `src/canvas.c` here is
Zell's own code and holds none of either.

The build also links Neuronte (`libneuronte.a`)
and loads its weight file at run time. Neuronte is MIT licensed, and its
weights and shapes were made for that project. Neither is copied into
this repository.

## Paradee

Answers are spoken by Paradee 8M, voice `bm_fable`, when
`/usr/lib/kilix/paradee` and its Python are installed.
`tools/paradee_speak.py` calls that ONNX. The weights are not in this
repository. Paradee is Apache-2.0.

## Zell Neuronte 0.1.0 artwork

The cave, cast, workstation sheet and walk atlas were generated for this
version with the built-in image generation tool. Source PNGs and production
prompts live under `assets/v0.1.0`. They are compiled separately from the legacy
Shellda and Kilix Land assets. Kilix wears a green fantasy adventurer outfit.

## Byte (wandering geek) artwork

Byte's sprite atlas (`assets/v0.1.1/geek.png`) and speech bubble frame
(`assets/v0.1.1/geek-speech-bubble.png`) were generated with the built-in
image generation tool. Prompts are recorded under their file names in
`assets/v0.1.1/os-art-prompts.json`.

## Zell 0.1.2 dialogue portraits

The 22 portraits in `assets/v0.1.2/portraits/` were created with the
built-in image generation tool, prompts in assets/v0.1.2/portraits/prompts.json.
Character identities and costumes reference the existing generated sprite
atlases in `assets/v0.1.0/` and `assets/v0.1.1/`. PIL was used to crop
reference frames, convert and resize portraits to 256×256 RGBA, and assemble
the labeled contact sheet. No existing busts were reused. Source mappings
and validation details are recorded in `assets/v0.1.2/portraits/REPORT.md`.
## Zell 0.1.2 arcade attract-screen artwork

The 20 game monitor illustrations in `assets/v0.1.2/arcade/` were created
with the built-in image generation tool. Exact prompts and revisions are in
`assets/v0.1.2/arcade/prompts.json`; research references, file sizes and
verification notes are in `assets/v0.1.2/arcade/REPORT.md`.
Local game READMEs, gameplay screenshots, launcher/catalog metadata and the
existing orange-cat sprite atlas informed the subjects. The Doom, DOSBox,
Minesweeper and Solitaire images are original genre illustrations, without
copied logos, characters, interfaces or trade dress. No third-party game
artwork was copied into these assets. Pillow converted and resized the
generated images to opaque 320×240 RGB PNGs and assembled the labeled
`contact-sheet.png`; the individual monitor images contain no text.

## Zell 0.1.2 Game Room potted plant artwork

The plant in `assets/v0.1.2/props/` was generated with the built-in image
generation tool using Zell's existing Game Room background as a style
reference. Pillow prepared the transparent sprite and applied the idle sway
to its foliage while keeping the tub pixels identical. The exact generation
prompts are in `assets/v0.1.2/props/prompts.json`.

## Zell 0.1.2 Game Room card table artwork

`assets/v0.1.2/props/card-table.png` was generated with the built-in image
generation tool using Zell's existing Game Room background as a style
reference. Pillow prepared the transparent sprite. The cards use generic
suit pips and original card backs. The exact prompt is recorded in
`assets/v0.1.2/props/prompts.json`.

## Zell 0.1.2 Game Room aquarium artwork

The aquarium and six two-frame fish sprites in `assets/v0.1.2/props/` were
created with the built-in image generation tool. Existing Zell Game Room art
informed the style. The Kilix Fishtank README and embedded fish sprites
informed the species appearance. The final cutouts use generated pixels,
with Pillow used for resizing and alpha checks. The exact generation
prompts are recorded in `assets/v0.1.2/props/prompts.json`.
