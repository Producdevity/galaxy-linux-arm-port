# PortMaster package layout

```
Super Mario Galaxy.sh        launcher (PortMaster control.txt conventions)
galaxy/
  galaxy                     runtime executable
  galaxy-setup               on-device preparation tool (src/setup)
  galaxy-prepare.sh          PortMaster patcher script around galaxy-setup
  galaxy-gamedata.sha1       tools/assets/RMGE01-rev0-gamedata.sha1
  gamefiles/README.txt       where users put their disc image
  licenses/LICENSE.zstd.txt  third_party/zstd/LICENSE (linked into galaxy-setup)
```

Users copy one `.rvz` (or `.wia`) image of their own disc into
`galaxy/gamefiles`. Until `gamedata/.prepared` and the three `embedded/` assets
exist, the launcher runs PortMaster's patcher UI (`utils/patcher.txt`) with
`galaxy-prepare.sh`, which streams galaxy-setup's progress lines and turns its
`ERROR:` line into the patcher's `PATCH_FAIL_MSG:` / `Patching process failed!`
pair. The disc image is never modified or deleted. Saves live in `galaxy/saves`.

Not yet produced by the build: the `galaxy` runtime executable (the device
runtime is currently the private development probe). The aarch64
`galaxy-setup` (built as `build/aarch64/galaxy-setup`) still needs copying into
the package with the license file.
