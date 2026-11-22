# Second screen

On a device with two screens, such as the Anbernic RG DS, the second screen shows
the pause menu's status plates and works as a touch pointer. Single-screen devices
run as before: `spo_screen_open` reports `SPO_UNSUPPORTED` and nothing else
starts.

## What it shows

The top and bottom plates of the game's own pause menu (`PauseMenu.arc`), drawn
from the disc with the game's fonts and icons:

- the galaxy name and the current mission, with the galaxy's star row (owned stars
  in gold, missing ones as shadows);
- Power Stars, lives (Mario's or Luigi's face), coins and Star Bits.

The menu's buttons, letter and background are left out. Panes take their values
from the end of the menu's appear animation; the star row takes `star.brlan` at
the frame the pause menu sets. The counters move as `PauseMenu::appear` moves them
for longer numbers. The layout keeps its 608x456 shape, scaled to fit and centred.
Outside a galaxy (title, file select: no galaxy name) the screen stays black.

## Data flow

`GameScene::update` (Petari patch 0210) computes the figures as
`PauseMenu::appear` and `PauseMenu::updateStarPane` do, every fourth logic frame,
and only while a second screen is open. `second_screen_status.cpp` keeps the
latest copy and asks the overlay to redraw only when it changed. A status that is
not republished within a second (the game left GameScene) blanks the screen; the
check runs once per presented frame.

The screen thread of sbc-port-overlay draws with its own GLES context
(`second_screen_view.cpp`). It loads the layout and fonts on its first draw and
decodes the GX textures (I4, I8, IA4, IA8, RGB565, RGB5A3) itself. Nothing of the
game's GL state is read, so the game's context needs no flush. Draws are capped at
30 Hz and happen only after a change.

The layout renderer covers what these plates use: picture and text panes, NW4R's
default material (`mix(colour 0, colour 1, texture) * vertex colour`), influenced
alpha, base positions, text positions and alignment, and picture-font tags
(`'0' + tag`, with tag 0x2B as the player's face).

## Touch

The first finger down on the second screen drives the Wii Remote pointer:
x and y across the second screen map to the whole game screen. The pointer stays
where the finger lifts, and the sticks move it from there.

- On screens that use the pointer (`menu_pointer()`, patch 0200), touch presses A
  150 ms after the pointer lands, and holds it while the finger stays down. The game's
  buttons take A only after the pointer has hovered them for a few frames.
- In play, a tap (under 300 ms, under 4% of the screen of travel) fires a Star Bit
  at the touched point (B).

Touch on the game screen itself is not used.
