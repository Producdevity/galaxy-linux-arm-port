# Native GX texture SDK boundary

Patch 0040 links the actual pinned Petari `GXTexture.c` to the typed writer and
bounded source registry. It adds texture-coordinate scale dirty bit 1; supported
SDK dirty bits are now `0x19`. Other dirty bits still fail. This supplies texture
state and data to the independent decoder and snapshot API, not a GLES renderer.

## Objects and pointers

Every native consumer sees the same named public texture structures in
`GXStruct.h`; the private types are aliases of those structures. The choice is
independent of the writer target's `GALAXY_NATIVE_GX` flag. On LP64, `GXTexObj` is
40 bytes with alignment 8 and a full-width `userData` pointer. Texture, palette
and region objects can be assigned, put in arrays or returned by value. They do
not own source registrations. Native loads use local copies when inserting BP
register IDs into const input objects. No opaque `u32[]` alias or object-address
side table is involved. Existing native consumers must be rebuilt together.

Register canonical tiled image/palette bytes with an explicit allocation extent
before their SDK initializer. Keep that allocation and its `NativeSource` alive
through every use, including recorded lists. Texture initialization checks the
base image footprint; loading checks levels through `ceil(max LOD)`, capped at
1x1, for mip filters. Non-mip filters require only level zero. This permits a
caller to configure a smaller final LOD range after initialization. Dimensions
and format calculate required reads; they never establish an allocation bound.

The selected pointer may be an interior 32-byte-offset view of the registration.
The native pointer itself need not be a GX physical address. Its token must fit
BP's 24-bit address field after shifting by five; addresses at or above
`0x20000000` and misaligned offsets fail instead of being truncated. The registry's
larger CP address arena does not remove this texture restriction. Registrations
are stable across frames; tokens are not recycled. The SDK bridge's documented
long-session lease/epoch work remains required before full-game integration.

`GXGetTexObjAll` resolves the token back to the live, full-width native pointer;
expired sources fail. `GXGetTexObjUserData` preserves the native pointer without
interpreting it. Pure object getters do not read source bytes and can be used by
region callbacks.

On the console the texture, palette and region initializers only fill the
caller's object, and scene setup calls them on its loading thread (WarpPod builds
JUTTextures there). Patch 0171 gives them an object guard: on the GX owner it is
the ordinary SDK guard; on other threads it only requires a bound, healthy
context. Image lookups then take the registry lock without the owner's
reentrancy state, and failures latch on the context. Loads, state and command
writers still require the owner.

## State, palettes and callbacks

The linked source supplies texture/CI initialization, LOD/wrap/user-data/TLUT
setters and getters, cached texture loads, TLUT initialization/loading, cache
and preload-region description, manual/automatic SU scales, cache invalidation,
region callback setters and TMEM configuration register emission. All six min
filters, both mag filters, all three anisotropy values, wrap modes, min/max LOD,
bias, bias clamp and edge LOD remain the actual SDK encodings and clamps. All 27
formats handled by the source's tile-layout switch retain their metadata and BP
format bits, including copy/depth variants; this does not implement EFB copying.
Unknown layouts (including `GX_CTF_YUVA8`, absent from that switch) fail.

Context initialization takes the texture cache address table, 24 cache regions,
20 TLUT regions, default region selection and BP/SU IDs from `GXInit.c`. It emits
no commands and is not full hardware `GXInit`. The texture flush emits the same
cached BP mask as `GXBump.c::__GXFlushTextureState`; unrelated dirty bit 2 remains
unsupported. Actual `__GXSetSUTexRegs` preserves SU bias/cylindrical fields and
updates automatic dimensions before a draw, flush or display-list boundary.
Manual scale disables automatic replacement for that coordinate.

TLUT loading validates the selected region's actual 32-byte transfer count,
not just the initializer's entry count. A default 256-entry region transfers
512 bytes even when an object was initialized with 16 entries. Supply a suitably
bounded region/source; the bridge neither invents padding nor reads adjacent
allocations. The decoder owns loaded palette generations, so source mutations
become visible only on the next TLUT load. A synchronous draw sink must own its
texture snapshot before returning, just as for vertices.

Default callbacks select the SDK-initialized regions. Custom callbacks may select
caller-owned, preinitialized regions and inspect object getters. Arbitrary TLUT
names are retained for custom callbacks; the default callback accepts 0..19.
Returned region pointers must remain valid through the synchronous SDK load.
Callbacks cannot mutate SDK state, write commands, register/release sources or
invoke display-list operations. Exceptions and reentry latch the first error;
no C exception escapes. Display-list context saving restores callbacks and
context-owned region data. Recording captures commands, not callback functions,
and does not extend external region/source lifetime.

Describing a preload region is supported, but sampling from preloaded TMEM is
explicitly rejected because that memory path is not implemented. No texture
preload/copy engine, GPU-cache coherence, generic SDK fallback or renderer is
claimed. The independent texture snapshot retains its existing gates: in
particular CMPR arithmetic requires explicit opt-in, and unsupported sampler
combinations remain errors. Preserving a BP field is not proof of GLES fidelity.

## Verification and sources

Tests compile a C consumer without the writer target flag and exercise actual
C APIs from C/C++, object copies/canaries, pointers above 4 GiB, all map IDs,
formats and min filters, mip levels and sampler fields, all CI/TLUT formats,
same-frame image/palette snapshots, source expiry, callback errors, context
saving, SU state and deterministic BP-token representability failure. These are
host/target executable contracts, not gameplay or rendered-image acceptance.

Implementation inputs are pinned Petari `470e9cea4476`: `GXTexture.c`, texture
headers, `GXInit.c` texture setup/callbacks, `GXBump.c` texture flush, and the
native independent GX command/texture modules. Relevant callers are
`nw4r::ut::CharWriter`, `nw4r::lyt::TexMap::Set`, and `JUTTexture::getTexObj`.
No predecessor port implementation is used.
