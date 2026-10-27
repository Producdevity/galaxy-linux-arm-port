# Native speaker resources

SpkTable reads serialized big-endian parameters and 32-bit name offsets into
owned native metadata. SpkWave reads the declared resource extent, wave offsets,
byte lengths and loop positions, converting signed big-endian PCM16 into owned
native samples. Canonical archive bytes remain immutable. Reload replaces owned
storage only after parsing succeeds; copying these owners is disabled.

Pointer-only inputs require an exact live native archive resource or expandable
JKR allocation. Unknown/interior pointers and invalid extents fail. Native
metadata can outlive the input bytes, but mResource remains an identity only;
callers must not use it as a relocated wire image. Speaker output/device mixing
is outside this reader. No Wii speaker transport is emulated by these classes.

Tests compare every parameter, name, loop position and all 110,873 PCM samples
in the original 34-wave SpkRes.arc, verify immutable source bytes and reload,
and exercise signed boundary samples and invalid indices. This is resource
loading proof, not audible output, DSP synthesis or game boot.

`SpkData` decodes the table and waves directly from bounded immutable archive
views under a synchronous audio-resource scope. It does not request mutable
member copies. The original 256 KiB speaker archive heap therefore holds its
source and metadata without duplicating the 110,873-sample PCM payload. Decoded
samples and names remain owned by the consumer. Compressed inner members fail.
Host sanitizers and SP verify every original field/sample after archive teardown,
zero archive-cache bytes and exact heap restoration. Real SP game startup passes
speaker loading and next rejects unsupported native DSP effects processing.
