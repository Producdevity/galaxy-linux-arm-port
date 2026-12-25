# Third-party notices

## Petari

`third_party/petari` is the work of SMGCommunity and Petari contributors:
https://github.com/SMGCommunity/Petari. It is dedicated under CC0-1.0, see
`third_party/petari/LICENSE`. Petari also credits the doldecomp bte, tp JSystem
and ogws projects. The revision is recorded in the submodule and
`third_party/petari.lock.json`.

Game data comes from the player's disc and is not covered by Petari's license.

## Starlet

The game draws through Starlet, the GameCube and Wii compatibility layer in
`third_party/starlet` (or `GALAXY_STARLET_DIR`), licensed under the GNU General
Public License, version 3.
The PortMaster package ships its license as `licenses/LICENSE.starlet.txt`.

## Zstandard

`galaxy-setup` contains the Zstandard decompressor
(https://github.com/facebook/zstd) through Starlet's disc module. It is
BSD-licensed, and the PortMaster package ships its license as
`licenses/LICENSE.zstd.txt`.

## sbc-port-overlay

The settings menu and performance overlay come from
[sbc-port-overlay](https://github.com/Producdevity/sbc-port-overlay), pinned in
`third_party/sbc-port-overlay` and licensed under the MIT License. The
PortMaster package ships its license as `licenses/LICENSE.sbc-port-overlay.txt`.
It includes the Spleen font (https://github.com/fcambus/spleen), BSD 2-Clause,
shipped as `licenses/LICENSE.spleen.txt`.

## Kenney Input Prompts

The handheld button glyphs in `src/platform/button_glyphs` are drawn from
Kenney's Input Prompts 1.5a (https://kenney.nl/assets/input-prompts), dedicated
to the public domain under CC0 1.0. Its license file is kept as
`src/platform/button_glyphs/LICENSE.kenney.txt`, and the PortMaster package ships
it as `licenses/LICENSE.kenney.txt`.
