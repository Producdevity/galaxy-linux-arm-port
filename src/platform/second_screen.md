# Second screen

On a device with two screens, such as the Anbernic RG DS, the second screen shows
the pause menu's status plates and works as a touch pointer. Single-screen devices
run as before: `spo_screen_open` reports `SPO_UNSUPPORTED` and nothing else
starts.

## What it shows

The game's own pause screen (`PauseMenu.arc`), drawn from the disc with the
game's fonts and icons over the star select's sky:

- the galaxy name and the current mission, with the galaxy's star row (owned stars
  in gold, missing ones as shadows);
- in the middle, the galaxy's missions as the star select would offer them: the
  normal missions up to the first one without its star, hidden ones already won,
  and the current one. Each row has a gold star (won) or a faint one, and the
  current row is bright. In the purple coin mission, its row ends with
  `collected/100`;
- Power Stars, lives (Mario's or Luigi's face), coins and Star Bits.

The sky is `scenarioselectsky.bdl` from `ScenarioSelectSky.arc`: its star dots
(I4) and nebula band (CMPR) over the material's base colour. The menu's `BG`
pane dims it with its striped `ImSysBG` texture. Mission rows reuse the menu's
`ShaStarA`/`PicStarA` and `ShaScenario`/`TxtScenario` panes; names come from
the game's scenario messages. The menu's empty star is a dark shadow that the sky
hides, so empty rows show a faint gold star. The menu's buttons and letter are
left out. Panes take their values
from the end of the menu's appear animation; the star row takes `star.brlan` at
the frame the pause menu sets. The counters move as `PauseMenu::appear` moves them
for longer numbers. The layout keeps its 608x456 shape, scaled to fit and centred.
Outside a galaxy (title, file select: no galaxy name) the screen shows only the sky.

## Data flow

`GameScene::update` (Petari patch 0210) computes the figures as
`PauseMenu::appear` and `PauseMenu::updateStarPane` do, every fourth logic frame,
and only while a second screen is open. `second_screen_status.cpp` keeps the
latest copy and asks the overlay to redraw only when it changed. A status that is
not republished within a second (the game left GameScene) leaves only the sky; the
check runs once per presented frame.

The screen thread of sbc-port-overlay draws with its own GLES context
(`second_screen_view.cpp`). It loads the layout and fonts on its first draw and
decodes the GX textures (I4, I8, IA4, IA8, RGB565, RGB5A3, CMPR) itself. Draws are capped
at 30 Hz and happen only after a change.

The layout renderer covers what these panes use: picture and text panes, NW4R's
default material (`mix(colour 0, colour 1, texture) * vertex colour`), texture
wrap modes and the scale and translation of texture SRTs, influenced
alpha, base positions, text positions and alignment, and picture-font tags
(`'0' + tag`, with tag 0x2B as the player's face).

## Touch

The first finger down on the second screen drives the Wii Remote pointer:
x and y across the second screen map to the whole game screen. On the game screen
itself, a finger points exactly where it touches: its position maps into the game
image inside the window, and touches on the letterbox or pillarbox bars are
ignored. Both use the same pointer and taps. The pointer stays where the finger
lifts, and the sticks move it from there.

- On screens that use the pointer (`menu_pointer()`, patch 0200), touch presses A
  150 ms after the pointer lands, and holds it while the finger stays down. The game's
  buttons take A only after the pointer has hovered them for a few frames.
- In play, a tap (under 300 ms, under 4% of the screen of travel) fires a Star Bit
  at the touched point (B).

While the overlay menu has the input, a new touch on the game screen is ignored and
a held one lets go. Game-screen touch works only while a second screen is open, and
needs SDL 2.0.12 or later (the finger event's window); single-screen devices are
unchanged.
