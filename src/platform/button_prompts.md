# Handheld button prompts

The game's button prompts show the handheld controls that `sdl_input.md` maps to
the Wii controls. Petari patch 0198 calls this module at three load points, before
anything is drawn. Each edit is made in place: in the picture font's archive bytes
before ResFont attaches them, in the IconAButton archive's talk-icon textures when
a LayoutHolder indexes them, and in MessageData's decoded copy of `message.bmg`.
Nothing is copied.

Messages are the only text that uses the font's button glyphs; no layout text box
and no Petari code inserts them. Their cells are redrawn as follows:

| Code | Wii glyph | Handheld glyph |
|--|--|--|
| `0` | A | A, or jump's first button |
| `1` | B | B, or star_bit's first button |
| `5` | 1 (unused) | X, the spin, or spin's first button |
| `6` | 2 (unused) | Right stick; D-pad with fewer than two sticks |
| `?` | Nunchuk stick | Left stick; D-pad without sticks |
| `C` | D-pad | D-pad |
| `H` | + | Start |
| `I` | Z | L1, or crouch's first button |

A control's first button is the first in A, B, X, Y, L1, R1, L2, R2 order among
those `options.txt` gives it. C, Home, the Remote and the Nunchuk keep their glyphs,
since no message names their buttons. The talk icon's two A textures (48x48 with
its shadow and 40x40, IA4) are redrawn as jump's first button.

A message's Remote glyph stands for a gesture, so the text before it decides the
replacement. Colour tags are skipped and line breaks read as spaces.
- "shake" becomes "press" and takes the X glyph.
- "aim", "aim your", "point your" and "screen with" take the pointer glyph.
- "tilt", "twist", "hold", "hold your", "up your" and "up on" take the stick
  glyph, since patch 0189 steers the tilt controls with the stick.

The Ray's and the Star Ball's lessons open by asking for the Remote's basic
position ("Point your [Remote] at the screen", "hold [Remote] straight up"). With
the stick that position is the stick at rest, so those two lines, found by their
message labels, read "Let go of [stick]".

The two-player and connection messages keep the Remote. "[minus] or [plus]"
becomes "[plus]", because minus is unmapped. In the RMGE01 English messages, 45
messages change: 27 Remote glyphs become X, 5 the pointer and 14 the stick, and 3
pause prompts lose the minus.

A font or texture of another shape is left unchanged, with one log line.

The phrases were read from the USA disc's English, Spanish and French text. Glyphs
change on any disc, but PAL text that words a gesture differently keeps the Remote
glyph, as do German, Italian and Dutch, whose text hasn't been seen.

## Glyph images

`button_glyphs/` holds the images as 8-bit PAM files, 119 KB in all, with a cell
and both talk icons for each button a control can use. Only
`cmake/EmbedFiles.cmake` reads them, compiling them into the executable. The
shapes are Kenney's Input Prompts 1.5a Steam Deck vector icons (CC0,
`button_glyphs/LICENSE.kenney.txt`). `tools/make-button-glyphs.py` draws them like
the game's own buttons: white body, steel-blue rim lit from the upper right, black
outline and a dark symbol, box-filtered down from 8x. The script needs
ImageMagick 7 and the extracted pack:

```sh
tools/make-button-glyphs.py PATH/TO/kenney_input-prompts src/platform/button_glyphs
```

## Verification

`galaxy_button_prompts_test` checks:
- the message rules, including colour tags, word boundaries, minus removal and
  the two lesson lines;
- the glyph cells for each stick count, with untouched neighbours and gaps;
- that moved controls redraw their cells and the talk icon;
- idempotence;
- the talk textures;
- that fonts and textures of another shape are rejected.

Given an original `message.bmg` and `messageid.tbl`, it prints every message it
changes.
