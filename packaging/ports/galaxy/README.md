# PortMaster package layout

```
Super Mario Galaxy.sh        launcher (PortMaster control.txt conventions)
galaxy/
  galaxy                     runtime executable
  galaxy-setup               on-device preparation tool (src/setup)
  galaxy-prepare.sh          PortMaster patcher script around galaxy-setup
  galaxy-gamedata.sha1       tools/assets/RMGE01-rev0-gamedata.sha1
  gamefiles/README.txt       where users put their disc image
```

Users copy one `.rvz` (or `.wia`) image of their own disc into
`galaxy/gamefiles`. Until `gamedata/.prepared` and the three `embedded/` assets
exist, the launcher runs PortMaster's patcher UI (`utils/patcher.txt`) with
`galaxy-prepare.sh`, which streams galaxy-setup's progress lines and turns its
`ERROR:` line into the patcher's `PATCH_FAIL_MSG:` / `Patching process failed!`
pair. The disc image is never modified or deleted. Saves live in `galaxy/saves`.

Not yet produced by the build: the `galaxy` runtime executable (the device
runtime is currently the private development probe) and an aarch64
`galaxy-setup`, which needs a pinned Zstandard decoder for devices without
libzstd (the Miyoo Flip has none).
