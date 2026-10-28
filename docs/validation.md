# Validation status

This is a platform foundation, not a playable build. Game boot, full-speed
simulation/rendering, audio, saves, motion routes, sustained memory use and
PortMaster release installation have not passed end-to-end validation.

## H700/SP checkpoint, 2026-10-28

Scoped native vertex-array views now avoid per-index registry lookups and
canonical/native endian round trips. Views exist only during the synchronous
locked draw callback; retained snapshots still own their values. Short or
unavailable views fall back to bounded copies, and logical read limits remain.
All 112 host sanitizer tests pass, including native U16/S16/F32 values, NBT3,
mutations, partial views and concurrent source retirement.

On muos_35-sp, eight actual garden meshes match the previous implementation's
expanded attributes, indices and logical byte counts. Four scoped views per
mesh replace 8,424–122,496 copy calls. Same-input ABBA trials total 495.3 ms for
the previous decoder and 232.1 ms for the new path: 2.13x component speedup.
Garden rendering and normal movement/jump input continue without a GX failure.
Observed full-frame cadence is only 0.60–0.67 FPS; this is still unplayable and
is not a controlled whole-game speedup claim. Lighting/sky fidelity remains
unverified. Neither resolution nor shader/texture arithmetic was reduced.

The existing Yoshi save now reaches the fully rendered Peach Castle garden on
muos_35-sp. Normal D-pad and A inputs move Mario and trigger a visible jump.
The former projective-coordinate abort is resolved: ordinary floating-point
lookups admit signed Q and isolated zero-Q endpoints; indirect integer-coordinate
bounds remain enforced. A Mali fixture checks 100,000 nearest/clamp pixels
across five projective cases, including sign crossings, with exact expected
colors. This is candidate-model consistency, not original-Wii numerical proof.
The 112-test host sanitizer suite passes. Full moving-render fidelity, including
reported flickering effects, still requires verification.

Continuous garden rendering is approximately 0.5 FPS in the current diagnostic:
60 updates/presentations took 121.5 seconds after the opening iris. Vertex capture
consumed 43.4 seconds of that interval; preparation and driver costs remain
substantial. This is far below the performance requirement. The run peaked at
434,588 KiB process RSS with no swap; whole-device memory acceptance is pending.
The device stayed muted, both save files remained byte-identical, and the
frontend resumed after intentional diagnostic termination.

Bloom matrix arrays now have native-float source registrations owned by the
effect heap. The actual garden blur path passes seven observed 48-byte-stride
array bindings and continues rendering without the former missing-source error.
Bloom brightness and temporal fidelity still need reference comparisons.

The native title and file menus render at 640x480 and accept the existing save.
Play reaches GameScene and the opening storybook visibly renders, including
its comet illustration and text. Camera-animation loading and conservative
offscreen-particle rejection pass this route. Movie-player startup passes;
full movie playback and controllable gameplay remain unverified. Visible and
mixed-W geometry retain their existing guards.

The opening now reaches the visible letter and accepts its A-button input on
the SP without the former DSP filter abort. The DSP supports the observed
zero-feedback IIR gain, and the primary coefficient setter no longer reads
eight values from four-element inputs. General filters remain explicit
failures. Digital processing tests pass; audible output remains unverified
because the device stayed muted.
After the letter input, the arrival transition stops at an unsupported native
texture-copy option. Controllable gameplay remains unverified. This run peaked
at 366,288 KiB process RSS without swap; whole-device memory acceptance is pending.

All 111 host sanitizer tests pass. The installed Mac SDL compatibility library
requires its SDL3 directory in the test process library path; without it, a
loader error dialog blocks the input test before main. No system files changed.
H700 component tests cover native THP video,
audio, J3D matrix/vector helpers and both opening camera resources. The original
camera corpus contains 190 animations; first, middle and final samples pass.
Eight Mali clip-disabled X/Y cases retain identical pixels. These component
checks do not establish gameplay speed or full rendering fidelity. The latest
stopped run peaked at 351,324 KiB RSS without swap; this is not whole-device
1 GB memory acceptance. Audio remained muted throughout.

The default program cache now retains 128 programs instead of 32. A Mali test
cycles 40 distinct shaders three times: draw-program compilations fall from
120 to 40, with identical 3,502,080 color bytes and 27 depth samples. Both paths
also compile one depth-read helper. This proves working-set retention, not
whole-game FPS or a completed opening scene. In the actual opening
scene, shader compilation stops after warm-up. The storybook still runs at
approximately 0.3 FPS: 60 updates/presentations take 200–203 seconds, with about
30,000 logical primitive packets per frame. That is a diagnostic result with
GPU queries disabled; the game remains unplayable. The next private diagnostic
will omit intermediate intro captures to reach gameplay sooner; it cannot
certify the complete intro rendering path.

## Verified on 2026-10-27

The actual Petari game sources compile for AArch64. The last strict-link audit
reported 43 remaining SDK services; the private game diagnostic retains explicit
failure traps. Native startup now passes sound-name conversion, worker input,
loading-frame format changes, logo layout construction, J3D default textures,
utility depth clear, the strap picture's first textured draw and 98 stationed
models, including texture-matrix command expansion. Player-resource loading
now completes after 98 models. DPDPointer group construction and all nine pointer animations now pass on host/SP,
including original texture-pattern images. The latest frontend-launched run passes native banner metadata and isolated
NAND storage setup, displaying the original safety screen with zero GX errors. The pointer-blur failure was a big-endian BTI header read
as native integers; bounded standalone BTI loading now converts its metadata. The original 256-byte `revival.btk` loads with all samples
bounded by its physical extent.
The earlier LLVM out-of-memory message was caused by native model payloads
exhausting a fixed game heap, through the installed allocation-failure handler.
The original wrist-strap safety screen now renders visibly through VI at 640x480.
Scene transition now passes story-event lookup, async task submission, archive
and table loading, dialogue/HUD layout construction and screen-alpha texture
creation. Parser bookkeeping stays outside sealed resource/worker heaps; table
wrappers release host metadata through game-heap disposal. Light uploads and
screen-alpha resource creation use Petari's existing main-thread dispatcher.
Stationed archive caches prepare before trimming, adding 84,064 bytes in the
SP run and preventing the late ObjNameTable allocation failure.
Particle resources now load through a bounded JPAC adapter. All 3,327 original
effects create emitters; 225 textures retain their original pixels, numeric
animation data matches the source, and three heap-clear cycles release their
resources on host and SP. Callback arrays use native pointer widths. This
proves construction and startup scanning, not particle simulation or drawing.
The particle screen-texture replacement now uses the main-thread dispatcher.
MarineSnow texture creation now runs on the rendering thread, with copied BTI
resources owned by the consuming heap rather than its sealed source archive.
Model-instance construction now runs on the GX owner and retains the caller
heap. Mario drawing-resource initialization now completes on the GX owner.
Collision-shadow capture-texture creation now completes on the GX owner.
Resource holders now normalize standalone BTIs once at registration; texture
lookups share native headers with unchanged image/palette bytes. Flying-Mario
texture and footprint initialization complete on the GX owner. Immediate
animation and material display-list preparation also run there. Native collision
now passes the first stage mesh and startup continues loading stage models.
All 1,016 ObjectData KCL meshes pass native bounds calculations and repeated
resource disposal on host/SP; synthetic queries also cover generated meshes,
subdivisions and overlapping empty leaves. Original files remain unchanged.
Native RFL cached initialization now completes on host/SP, using primary Petari
sources, native model/database layouts, full-width callbacks and canonical Mii
records. All six default profiles and all 472 records in the original resource
bundle pass host sanitizers and SP checks. The asynchronous NAND worker retains
private paths inside the isolated profile and passes callback chaining, queue
exhaustion and shutdown tests. Write-safe transactions remain unavailable.
The latest real run passes RFL initialization and file-select character loading,
then stops when main-thread Mii initialization allocates from the small system
heap. The dispatcher now retains the submitting scene heap; the exact 295,680-byte
allocation regression passes on host/SP. The actual-game run now passes this allocation and reaches FileInfo layout
construction. Worker VI capability snapshots now pass
host/SP and actual startup. The latest run loads title-logo and Mii-selection layouts, constructs the Mii
icons with owned image storage, then reaches face-model generation. RFL GPU source registrations now pass real startup with zero GX errors, and
host/SP tests cover their native encodings, temporary frees and scene disposal.
The confirmed next service is GXCopyTex. The latest run exits after 42.56 seconds
at 232,004 KiB peak RSS with zero swap. The post-load
capture is black; no title/menu rendering or performance claim follows from this.
RFL face rendering and generated texture copies remain unverified.
Copied J3D headers retain bounded image and palette tokens in their original
32-byte layout, removing cross-allocation address truncation. Actual copy/bind and expired-token tests pass on host/SP
for all 221 standalone BTIs, including allocations more than 4 GiB apart.
Title screen, gameplay, game music/effects and gameplay FPS remain unproven.

- All 98 host ASan/UBSan tests pass with UBSan errors fatal. Worker-input concurrency also passes TSan;
  actual original sound-name/layout corpora and J3D texture tests pass on SP.
- The owned BMD3/BDL3/BDL4/BMT3 normalizer accepts all 1,761 model files in
  1,844 original ObjectData archives under host sanitizers. This establishes
  ingestion, without proving construction or rendering of that entire corpus.
  The real Petari hand-model factory passes on SP: joint transforms/radius/bounds
  and texture metadata match original bytes, all 21 GPU ranges round-trip exactly,
  freeing the input preserves model storage, and deletion releases GPU leases.
  Packed envelope indices, absent-table sentinels and canonical texture-command
  indices have regression coverage; the original input remains unchanged.
- Native shape-command expansion preserves canonical counts and vertex bytes,
  rejects truncated commands and retains a GPU lease for each replacement.
  Model and expanded-shape storage participate in Petari heap disposal; three
  repeated heap clears restore GPU registrations and arena free space on host/SP.
- All 4,752 animation files in 1,844 original ObjectData archives normalize
  under host sanitizers. Final blocks may omit up to 31 bytes of unused padding;
  every table/sample remains bounded by physical input. The exact failing BTK
  and its three companion animations load through Petari on host/SP. All 531
  MarioAnime animations also load on host/SP; exact sample values and repeated
  scene disposal pass with host-owned payloads.
- All 221 standalone ObjectData BTIs bind through actual JUTTexture/SDK and
  decode with the existing explicit CMPR candidate on host sanitizers and SP.
  Input bytes stay immutable; owned headers/pixels survive input disposal, and
  heap clearing releases GPU leases. NAND banner metadata uses bounded native
  UTF-16 code units; synchronous native NAND storage tests pass on host/SP, including persistent
  binary I/O, worker handles, banner moves, path bounds and rollback.
  Complete game-save serialization and power-loss behavior remain unverified.
- All 3,487 original sound names round-trip through the real converter, including
  canonical numeric sound identities and full-name hash collision handling.
- Normal frontend-owned SP graphics checks pass 9,047,040 clear/J2D comparisons,
  plus 1,024 pure-pixel-shader component comparisons. RGB8 alpha/dither flags and
  complete opaque RGBA6-to-RGB8 replacement preserve expected pixels. The earlier
  XFB/VI suite separately passed 8,928,000 comparisons. These establish candidate
  CPU/GPU consistency, without original-Wii precision proof.
- All six original remix groups and all 110,873 speaker PCM samples match native
  metadata on host/SP. Speaker decoding uses the original 256 KiB archive heap
  with zero member-cache bytes; it does not establish speaker output.
- Original safety-screen CPU draw preparation on SP measured 27.1-27.5 ms/frame
  without decoded-texture reuse and 2.9-3.2 ms/frame with it, in two alternating
  pairs of 120 headless draws. The cache retained 1,347,584 bytes. The renderer's
  direct command path now owns a content-checked decoding cache; host/SP dispatch
  tests cover changed/restored pixels, sampler variants, source failures, limits
  and owner/failure gates. GPU/frame-time and gameplay gains remain unmeasured.
- Game arenas reserve 48+96 MiB, including 3 MiB for audio. Stationed primary
  and archive heaps reserve 18 and 40 MiB, with 10 MiB player child heaps.
  Native model/shape/animation payloads and parser bookkeeping use host storage,
  with game-heap disposer anchors for cleanup.
  Recent startup runs peaked below 228,000 KiB process RSS; sampled device available
  memory stayed above 652 MiB, with no swap. This short trace does not establish
  sustained total physical/driver RAM use.
- Layout TPL registrations now remain stable across draws and are shared by
  exact resource identity. Host/SP tests prove repeat draws with a token budget
  that fits one source set, and scene disposal releases all leases. This fixes
  the 51-second safety-screen token exhaustion reproduced in the prior game run;
  the corrected frontend-launched run reaches 1,200 VI presentations without
  that exhaustion. Layout source anchors are allocated during Build, before
  heap trimming; host/SP tests draw with less than 56 bytes of free owner-heap
  space. General token
  recycling and replaced render-target lifetimes remain open.
- Font resources now retain validated sheet registrations automatically. Host/SP
  tests cover all five original Font.arc files, localized message/picture glyphs,
  independent/copy ownership, same-address reattachment and scene clearing.
  CharWriter's cache includes native source identity. The frontend-launched
  safety screen renders cleanly; later text screens remain unverified.
  The firmware-mapped physical SP controller is connected to the diagnostic;
  a measured A press reaches native WPAD_BUTTON_A. Host SDL fixtures cover A+B,
  D-pad/analog movement, pointer bounds and disconnect; the SP SDL build has no
  virtual-joystick support. Gameplay controls/motion remain unverified.

Current device: RG35XX SP, H700, muOS 2601.0 (`bc38efa0`), firmware SDL 2.28.5,
Mali-G31 GLES 3.2, 640x480 presentation and original 640x456 EFB. Tests remain
volume 0, muted and SPK off. Other firmware/device coverage remains open.

## Earlier foundation checks on 2026-10-26

| Component | Evidence | Boundary |
| --- | --- | --- |
| Native DSP startup/control | Host ASan/UBSan and RG35XX SP, actual JASDsp callers | Full-width setup/frame buffers, seven idle subframes and actual completion mailbox; active voices/effects explicitly rejected; no sound synthesis, AI device pacing or game boot |
| Native stream ARAM boundary | Host ASan/UBSan and RG35XX SP, actual stream callers compile | Checked 32-bit offsets, full-width DMA/DSP backing views and rejected high-address aliases/out-of-range reads; not stream playback |
| Native JAS memory helpers | Host ASan/UBSan and RG35XX SP, misaligned buffers and guarded extents | Exact general-copy/zero sizes, original fast-helper 16-byte blocks and signed stereo interleave; no DSP/playback proof |
| Native chord/music-effect resources | Host ASan/UBSan and RG35XX SP, all original JaiChord/JaiMe members | 73 chord tables, 40 parameter entries and 40 sequence positions in expandable/solid heaps; actual selection/getters/reload, immutable input and owned metadata; not music sequencing/playback |
| Native BAA startup reader | Host ASan/UBSan, original SMR.szs, AArch64 build and RG35XX SP | 99 real command callbacks, including 48 wave and 48 bank entries; bounded/endian-correct command dispatch, not child-bank decoding or DSP playback |
| Native audio identities and JAS heap | Host ASan/UBSan and RG35XX SP actual JAS/JAU tests | High-bit animation identities, aligned native roots, interior-gap/head/tail allocation, ARAM slot release and recursive teardown; no DSP or audio playback |
| Combined native startup owner | Host ASan/UBSan and RG35XX SP (muOS 2601.0), constructor rollback and two service lifetimes | Actual Petari root heaps, original title archive DVD read, clock and VI; headless, no game boot; SP peak process RSS 102,384 KiB |
| Native ABI and arithmetic | Host ASan/UBSan, optimized build, AArch64 build and H700 execution | Selected actual Petari sources; not whole-game linking |
| Native matrix routines | Host ASan/UBSan and H700 tests against independent matrix calculations | Original caller surface and alias contracts; reciprocal estimates and full-scene precision remain unverified |
| GX command/state and owned vertices | Host sanitizers and H700 CPU tests | Geometry/state lifetime; not game rendering |
| Native GD/J3D material lists | Host ASan/UBSan and H700 actual-encoder replay tests | Command bytes, native resource tokens, mutable palette/vertex replay and bounds; not full-model rendering |
| Native J3D transforms | Host ASan/UBSan and H700 tests | Four PPC-only normal/projection routines; Gekko estimate-bit identity and full-scene precision remain unverified |
| Native GX SDK vertex/list bridge | Independent review, 52,800 parser comparisons, host sanitizers and H700 actual C/C++ SDK tests | Vertex state, bounded lists and source lifetimes; full GX state and GLES scene rendering remain separate |
| Native VI / frame waits | Host sanitizers and H700 clock/callback tests | 60 NTSC retraces in 1.001092 s; owner-thread scheduling, not physical presentation or gameplay FPS |
| Native GX startup/copy state | Host sanitizers and H700 actual SDK tests | Defaults, bounded native resources, PE state and copy formulas; copy effects/completion remain open |
| DrawSync message widths | Host sanitizers and H700 actual worker tests | Full-width FIFO identities, token handling and stop/join; GX controls recorded by test doubles |
| Native JSU streams / engine C++ | Host sanitizers, actual source builds and H700 tests | Pointer-safe byte transfers, seek bounds, vector construction and square root; typed asset ingestion remains open |
| Native clock/calendar | Host ASan/UBSan and H700 tests | Wii-frequency monotonic timing, UTC calendar and OS sleep units; alarms/video/audio cadence remain separate |
| Native JKR/JAS worker lifecycle | Independent failure reproductions, ASan/UBSan, TSan and H700 tests with real game allocation | Cooperative thread/queue/mutex contracts; game-wide callbacks and shutdown remain unverified |
| Native alarm service | Independent concurrency review, ASan/UBSan, TSan and H700 tests | Timer ordering, callback cancellation and shutdown; GPU watchdog and audio integration remain separate |
| Native named task executor | Host ASan/UBSan, TSan and H700 tests | Actual executor/functor ownership, bounded queues and teardown; not game-wide concurrency |
| Native UTF-16 text | Host ASan/UBSan and H700 tests with actual file-select and nw4r reader code | Text widths and admitted formatting; BMG/tag rendering and RFL wire data remain separate |
| Native fonts | Host ASan/UBSan, six original fonts and H700 actual-caller tests | 393,216 character lookups and bounded font publication; glyph drawing and BRLYT rendering remain separate |
| Native messages and tags | Host ASan/UBSan, 13 original BMG files and H700 actual-caller tests | 7,462 decoded messages; glyph/font/layout rendering remains separate |
| Native game memory helpers | Host ASan/UBSan and H700 actual memory/message tests | Unaligned copies, overlap, allocation pairing and BE checksum; save-file ingestion remains separate |
| Native game root arenas / ARAM | Host ASan/UBSan and H700 bootstrap/transfer tests | Two caller-owned roots, full-width RAM pointers, bounded ARAM offsets and teardown; no DSP/audio acceptance |
| Native game pointer contracts | Host sanitizers, actual caller builds and H700 tests | Camera pointer copy, gravity host identity and pointer/index tables; collision/model payload decoding remains open |
| Native skeletal transforms | Host sanitizers and H700 actual-buffer tests | Weighted envelopes, scale flags and matrix arrays; normal-matrix setup and model ingestion remain open |
| Native JKR expandable heaps | Independent review, ASan/UBSan, TSan, optimized builds and H700 tests | Allocation/ownership contracts; not full-game memory pressure |
| Native solid scene/audio heaps | Independent review, ASan/UBSan, TSan and H700 tests | Head/tail allocation and quiescent rewind/destruction; whole-scene lifetime and RAM pressure remain unverified |
| GX transform and lighting | Host sanitizer tests, AArch64/H700 CPU tests and seven H700 GLES cases | 7,728 transform-feedback values; candidate arithmetic consistency, not original-GX precision |
| Native JAS pools and task payloads | Independent pool review, host sanitizers, actual caller object builds and H700 CPU tests | Native allocation/copy contracts; scheduler and playback remain unverified |
| GX texture capture | Host sanitizer/H700 CPU tests and 602 original textures | Owned texels/palettes/mips; filtering and GPU uploads remain separate |
| TEV shader foundation | CPU oracle tests and 51 exact-pixel GLES cases on H700 | Explicit candidate arithmetic consistency; original-GX precision is unverified |
| Yaz0/RARC/BCSV readers | Host sanitizers, H700 fixtures and original-disc corpus | Does not validate J3D, audio, movie or RVL ARC semantics |
| Original disc file access | Host corpus and H700 CPU fixtures | 2,447 FST entries and 2,371 files opened with exact sizes and edge reads |
| Native asynchronous DVD service | Independent callback-order review, ASan/UBSan, TSan, original-file byte comparisons and H700 actual JKR tests | I/O and callback ownership; archive loading and shared game callback consumers remain separate |
| Native JKR archives | Host ASan/UBSan, 2,228 original archives and H700 actual-caller tests | 24,788 member byte comparisons; MEM mode, ownership and lookup, not payload rendering or audio DVD mode |
| Streaming native FileRipper | Host ASan/UBSan, four original startup archives and H700 tests | Direct-to-output decompression, exact bounds and cancellation; whole FileLoader publication remains separate |
| Native map tables | Independent ownership review, ASan/UBSan original corpus and H700 JMap fixtures | 14,181 tables / 4,971,957 cells through actual getters; stage ownership compiles, full placement remains unverified |
| Embedded startup resources | Host ASan/UBSan and H700 original-data tests | Actual galaxy progression/sort and ArchiveHolder calls; complete game initialization remains unverified |
| Native U8 layout archives | Host ASan/UBSan, four original archives and H700 C/C++ accessor tests | 339 entries / 320 files, immutable member views; layout/material/animation decoding remains separate |
| Original layouts and text | Host sanitizer corpus tests and normal-frontend H700 rendering | Original title/menu layouts and localized text; diagnostic composition, not GameSystem/title boot |
| CPU/GPU texture caches | 52-test host suite, H700 replay and pixel-identical title captures | Settled layout diagnostic improved from 42 to 688 frames per 20 seconds; not gameplay FPS or whole-device memory acceptance |
| GLES capability probe | Normal muOS frontend launch, framebuffer readback and screen capture | Feature semantics; not a frame-rate benchmark |
| Upstream preparation | Actual parent-to-pin-to-parent patch application and identical rollback digest | Source preparation; not gameplay after an update |

Target: RG35XX H, H700, muOS 2508.4 (`a55cdbe8`), firmware SDL 2.28.5,
Mali-G31 GLES 3.2 driver `r20p0`. The combined headless startup check also passed on RG35XX SP with muOS 2601.0
(`bc38efa0`); later SP graphics/audio-transport checks are listed above. Game input and audio playback remain unverified.
Other devices and firmware are unverified.
Tests kept volume at zero and the hardware speaker off. The original port's
save hash was unchanged after normal controller exit and capability testing.

The GLES probe passed a 640x456 RGBA8/D24 framebuffer, source-alpha blending,
two consecutive ARM framebuffer-fetch draws with independently written alpha,
and early-depth writes from a fragment shader that discards. The screen output
was 640x480. `GL_ARM_shader_framebuffer_fetch` is present;
`GL_EXT_blend_func_extended` is absent. These checks do not establish complete
GX EFB, TEV, copy, filtering or rasterization fidelity.

The TEV probe used the normal frontend launch/return path and a 640x456 RGBA8
framebuffer. All 51 cases matched their CPU results exactly with no GL errors,
including 17 discard cases. `fixed8_candidate_v1` is an explicit provisional
arithmetic model, not a claim of original-hardware equivalence. Texture sampling,
lighting, fog, indirect stages and EFB composition remain separate components.

Original input is RMGE01 revision 0. Its main DOL SHA1 matches Petari's
`config/RMGE01/build.sha1`. The asset corpus exercised 2,228 RARC archives,
14,179 BCSV tables, 4,971,544 typed cells and 49,576 path lookups without reader
or sanitizer errors. Four RVL ARC payloads and one JAudio payload are outside
those readers; movie/model/audio payload semantics remain separate work.

The update rehearsal used parent `f0b9b3a39c6858ab90381dada8828677c56edff6`
and pin `470e9cea44760a6c70851207a13c5caa68c4db37`, with the five-patch stack
at `a28568a`. That upstream step changes only AXAlloc.c, outside the current
native targets. Later compatibility patches and actual gameplay still need an
update/rollback acceptance run.

Private input, binary hashes, logs and captures remain outside version control.

## Primitive preparation checkpoint

The garden terrain contains 24,172 short strips in 29 matrix groups. Native
submission now combines each group's triangles without changing their order or
attributes. Original command streams remain available to CPU readers. Boundary
and heap-disposal tests pass; a separate comparison preserves every terrain
triangle attribute byte. Mali color/depth comparisons also pass. Actual-game
testing has reached the opening storybook with the compact streams; a current
continuous-gameplay FPS measurement is still pending.

Mario's file-menu irises and pupils now render on the SP. The primary material
accessor rejected valid 64-bit animation pointers using a Wii address limit;
the native patch returns the animation pointer directly. Actual-game traces now
resolve the normal action to the original open-eye texture. A separate SP
regression covers high native pointers, texture-frame changes, detach and null
bindings using the primary SDK consumers. All 111 host sanitizer tests pass.
No texture pixels, animation timings or shaders changed. This issue appeared
before primitive coalescing; other characters and gameplay still need coverage.
