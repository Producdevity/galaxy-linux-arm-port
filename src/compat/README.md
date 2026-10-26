# Native Petari math

`petari_native_math` links the patched upstream `JMath.cpp` and
`JMATrigonometric.cpp` with `native_math.cpp`. It supplies the native implementations
of the MW-only vector helpers, Hermite interpolation, reciprocal square root,
and the SDK vector/scale/concatenation operations used by those
helpers. These are real arithmetic implementations, not fallback success stubs.
The separate `petari_headers` target supplies native ABI declarations; linking it
alone does not supply the SDK or an allocator.

Implementation input is pristine Petari revision
`470e9cea44760a6c70851207a13c5caa68c4db37`, principally:

- `libs/JSystem/include/JSystem/{JMath/JMath.hpp,JGeometry/TVec.hpp}`
- `src/JSystem/JMath/{JMath.cpp,JMATrigonometric.cpp}`
- `src/RVL_SDK/mtx/{vec.c,mtx.c}`

The scalar translations preserve the instruction order and explicit fused
multiply-add sites. `-ffp-contract=off` prevents the native math target from
silently fusing other expressions. Temporary results support in-place operations;
the paired-single copy helpers support overlap. `subInternal` preserves the
upstream instruction sequence's reversed Z subtraction. Native trigonometric
table entries retain the two-float layout, names, and upstream initialization;
they no longer declare an incompatible replacement inside `std`. The
non-MSL absolute-value intrinsic callers use typed `std::fabs`; obsolete
`__fabs`/`__fabsf` declarations are removed to avoid glibc symbol collisions.

`galaxy::compat::reciprocal_sqrt(float)` evaluates a double-precision reciprocal
square root and rounds to float. The Gekko User Manual v1.2, printed p12-83,
permits relative estimate error up to 1/4096 and does not require a fixed estimate
bit pattern. Its signed-zero, infinity, negative-domain, and NaN result classes
are retained. The native implementation does not emulate FPSCR flags, NaN payload
propagation, Gekko denormal modes, or exact estimate bits. Native libm also does
not guarantee bit-identical original table entries. See the primary
[Gekko manual](https://doc.kodewerx.org/documents/gekko_user_manual.pdf), including
p2-43 for fused arithmetic and p12-194 for `ps_sum0` lane semantics.

`petari_native_math_test` executes actual patched Petari functions. It checks
copy overlap and sentinels, vector/matrix aliasing, fused cancellation, Hermite
against its polynomial, quaternion interpolation, table endpoints, estimate
special cases, and samples every normal float exponent plus subnormals. Caller
Newton-refinement bounds are checked for positive normal floats. The original
single-precision refinement can overflow its estimate square on tiny subnormal
inputs; that caller behavior has not been replaced or advertised as supported.

Remaining compatibility work includes SDK matrix operations beyond scale/concat,
solid/unit heap allocation, and broader source defects: unbounded float-to-integer trig
indices, NaN table indexing, generic `TVec2` helpers returning local references,
and integer-vector alias/alignment assumptions. These tests do not establish
whole-game linking, gameplay fidelity, or performance.

Native fixed-scale fast casts use the GQR2/3/5 zero-scale contracts initialized
by OSInitFastCast: truncation toward zero, saturation, NaN to the positive limit,
and exact u16-to-f32 conversion. The Gekko manual pp2-57/58 specifies these rules;
FSelect follows p12-85, including negative zero and NaN. Tests cover every u16
round trip and s16 integer boundary, fractional inputs, nonfinite values, and
C/C++ linkage. No dynamic GQR register emulation or FPSCR behavior is claimed.

The native JKRExpHeap implementation and allocation ownership contract are
documented in [heap.md](heap.md).
