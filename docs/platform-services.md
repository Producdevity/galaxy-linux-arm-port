# Platform services

`src/platform` implements the Wii SDK services Petari calls.
[Starlet](https://github.com/Producdevity/starlet) has GX, the OS layer, DVD, NAND and the host SDL
services. The port adds the parts below.

## Controls

The controls and options are listed in the [package README](../packaging/ports/smg/README.md).

The port reads face buttons by their printed Nintendo labels (A right, B below, X above, Y left).
SDL names them by position, so label A is SDL B. A firmware setting that swaps the face buttons
swaps them in the game too. Button prompts in the game's text and talk icon show the mapped handheld
buttons.

Two files in the save directory hold the options:

- `options.txt`: buttons for Remote A and B, the shake, C and Z (`jump`, `star_bit`, `spin`, `camera`,
  `crouch`, each any of `a b x y l1 r1 l2 r2`) and `display=` (`auto`, `fill` or a shape such as
  `3:2`). The game creates it with every option commented out. Bad lines are logged with their line
  number and keep the default. `GALAXY_ASPECT` in the environment overrides `display=`.
- `settings.txt`: what the pause menu's Options screen changes, plus `swap_r=1` and `swap_l=1`.

## Cutscene skip

Holding Select runs in-engine cutscenes at up to four logic frames per retrace. Holding it for
30 frames during a movie skips the movie. Messages still wait for A.

## Second screen

On a device with two screens, the second screen shows the pause menu's status plates and works as a
touch pointer. A touch on the game screen points where it lands, and a short tap during play fires a
Star Bit there. Touch on the game screen needs SDL 2.0.12 or later.

## Time and threads

- The timebase is 60,750,000 ticks per second (243 MHz bus / 4). Wall time is read once at start;
  later reads follow `CLOCK_MONOTONIC`.
- Game threads are host pthreads without priority scheduling, so code must not rely on priorities.
  Cancellation and suspension by another thread take effect only at blocking waits, yields and
  checkpoints.
- Callbacks that the console runs as interrupts (alarms, DVD, NAND, audio) run on service threads
  under the OS critical-section gate. Alarm callbacks must not block or call GLES.

## Frames

Game logic advances once per retrace at 60000/1001 Hz. Drawn frames come every 1 to 4 retraces,
chosen by `RenderPacer` from measured cost. The CMake option `GALAXY_RENDER_INTERVAL` (1 or 2) sets
the shortest interval. A frame that isn't drawn skips the work only drawing needs and keeps the last
XFB. An XFB is shown only after its display copy finishes.

## Audio

The AI transport pulls fixed slices from the SDL output at the rate JASDriver programs (32028 or
48043 Hz). Petari's DSP driver (`dsptask`, `dspproc`, `osdsp`) talks to `starlet::dsp`, which
models the game's microcode at the mailbox (`src/platform/native_dsp.cpp`).
`GALAXY_DSP_RECORD=FILE` records a run for Starlet's `dsp-replay`. Output uses the firmware's
default route, and the port doesn't change the system volume.

## Memory

The game gets two arenas, primary and secondary (ARAM and graphics), and creates its root heaps in
them. The secondary arena starts with the SDK's ARAM prefix and the audio data, followed by the
graphics heap.

## Disc setup

`galaxy-setup` extracts the user's RVZ or WIA image into `gamedata/` and `embedded/` using
`starlet::disc`. It accepts the USA (RMGE01) and European (RMGP01) discs. One build plays both. An
`EuEnglish` folder in the game files selects the European languages.
