# Player options

`options.txt` in the save directory holds the options a player edits by hand:
which buttons the movable controls use, and the picture's shape. It sits beside
`settings.txt`, which the game rewrites whenever a pause-menu option changes and
so cannot keep a player's comments or lines. The game never rewrites
`options.txt`; it only creates it when it is missing, before boot.

The created file lists every option with its default, commented out, so a later
release can change a default and every untouched file follows it. The package
does not contain the file, so updates leave it in place.

## Controls

`jump`, `star_bit`, `spin`, `camera` and `crouch` are Remote A and B, the shake,
and Nunchuk C and Z. Each takes one or more of `a`, `b`, `x`, `y`, `l1`, `r1`,
`l2` and `r2`, separated by spaces or commas. Face buttons are named as printed in
the Nintendo layout (`sdl_input.md`). The defaults are those of
`sdl_input.md`: `jump=a r1`, `star_bit=b r2`, `spin=x`, `camera=y`, `crouch=l1`;
`swap_r=1` in `settings.txt` makes them `jump=a r2` and `star_bit=b r1`. Start,
Select, Guide, the sticks and the D-pad are fixed, as are the triggers' pointer
and camera roles. A button may serve several controls.

## Display

`display=` is `auto`, `fill` or a shape `W:H`:
- `auto` keeps the earlier choice: the game's 16:9 on screens at least 1.54 wide
  per unit of height, 4:3 on the others.
- `fill` is the screen's own shape.
- A shape of 16:9 or wider gives the game's 16:9 and one of 4:3 or narrower gives
  4:3, with bars where the screen differs. A shape between uses the game's 16:9
  setting at that shape (`native_system.md`).

`GALAXY_ASPECT`, read from the environment, takes the same values and overrides
`display=`, for development.

## Errors

Keys and values ignore case. A line with an unknown key,
an unknown button, no button or an unusable shape is logged with its line number
and keeps the default. Startup logs the resulting controls and display.

`galaxy_port_options_test` checks the defaults, the template and that rereading
it keeps the defaults and the file, edits, rejected lines and display values.
