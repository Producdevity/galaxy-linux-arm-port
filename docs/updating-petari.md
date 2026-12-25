# Updating Petari

`third_party/petari` is an unmodified upstream checkout. Changes to it are Git patches in the order of
`patches/petari/series`. New platform code goes in `src/`. The build generates the patched sources, so
edits there are lost.

1. Move the submodule and `third_party/petari.lock.json` to the same commit.
2. Rebase the patches against the new source. The build applies them without fuzz or whitespace
   relaxation. Review every conflict and any changed data or platform behaviour.
3. Compare the generated code of the functions the patches touch. Upstream commits titled "cleanup" can
   change behaviour.
4. Run the host tests, then play the title screen, a galaxy and the Comet Observatory on a handheld.
5. Commit the submodule, the lock file and the rebased patches together.

`tools/prepare_petari.py` writes Petari's Shift-JIS narrow strings as octal escapes in the generated
sources. The original build uses sjiswrap; UTF-8 strings would not match the game's table entries.
Unicode-prefixed literals and comments stay unchanged.
