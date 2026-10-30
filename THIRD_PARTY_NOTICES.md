# Third-party notices

## Petari

The pristine `third_party/petari` dependency is the work of SMGCommunity and
Petari contributors: https://github.com/SMGCommunity/Petari.
Its CC0-1.0 dedication is retained in `third_party/petari/LICENSE`.
Petari also credits the doldecomp bte, tp JSystem and ogws projects; its upstream
notices remain intact. The exact source revision is recorded in the submodule
and `third_party/petari.lock.json`.

Game data is user supplied and is not covered by Petari's source license.

## FFmpeg runtime

Native movie video decoding uses FFmpeg's public libavcodec/libavutil API:
https://ffmpeg.org/. The build uses external development headers and loads the
matching installed runtime. FFmpeg is not vendored or redistributed here; its
license and build options must be accounted for if a runtime is later bundled.

## Zstandard

`galaxy-setup` links the decompressor from the pinned `third_party/zstd`
submodule (https://github.com/facebook/zstd), under its BSD license in
`third_party/zstd/LICENSE`. The PortMaster package ships it as
`licenses/LICENSE.zstd.txt`.
