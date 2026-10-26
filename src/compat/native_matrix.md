# RVL matrix contract

`native_matrix.cpp` replaces paired-single instruction bodies from pinned
Petari's RVL SDK. Patch 0034 retains the scalar `PSMTXRotAxisRad`, `C_MTXLookAt`,
projection and light-projection functions in their original source files.
`PSMTXScale` and `PSMTXConcat` remain in `native_math.cpp`.
`PSMTXRotRad` retains the game override from `Game/System/Overwrite.cpp`: JMath's
original radian lookup tables feed `PSMTXRotTrig`. Patch 0043 excludes the
duplicate native definition in the game translation unit. It does not substitute
libm trigonometry for the original table quantization.

All calculations use binary32 intermediates with implicit contraction disabled.
Explicit `std::fma` calls follow the original instruction grouping. In particular,
for a row `(a,b,c,d)` and vector `(x,y,z)`:

- `MultVec`: `fma(c,z,a*x) + fma(d,1,b*y)`.
- `MultVecSR`: `fma(c,z,a*x + b*y)`.
- `MultVecArraySR`: `fma(c,z,fma(b,y,a*x))` for output x/y;
  `fma(c,z,a*x) + b*y` for output z.

The inverse cofactor/determinant arithmetic and quaternion matrix arithmetic
retain their fused grouping. Native rounded `1.0f / value` replaces the PPC
reciprocal estimate and refinement sequence. This provides ordinary native
numerical accuracy, not identical Gekko estimate bits or FPSCR behavior.
Axis normalization uses the existing native reciprocal-square-root contract.
No fast-math, epsilon singularity threshold or nonfinite fallback is applied.
An exactly zero computed determinant returns 0 without changing the output;
nonzero and NaN determinants take the computation path and return 1. Overflow,
underflow and ill-conditioned inputs can consequently yield nonfinite or
inaccurate results. A return value of 1 does not certify a finite inverse.

Single matrix/vector operations support an output equal to an input. Array
transforms support disjoint arrays or exact in-place operation; arbitrary
partial overlap is outside the contract. Count 0 performs no access, and count 1
transforms one vector. These small counts safely extend the SDK's pipelined loop,
whose game/JParticle callers all pass 2. Copies preserve stored float bits.

The tests exercise the actual exported functions and retained scalar sources:
C linkage, cancellation-sensitive accumulation, aliases and canaries, singular
and near-singular returns, independent long-double elimination, Rodrigues
rotation, quaternion orthonormality, and GX projection depth (-1 near, 0 far).
Host tests and AArch64 linking do not establish gameplay or device performance.

Radian, degree and turn table indexing preserves the original rounded float
product followed by signed-word truncation/saturation, then low-bit table wrap.
This avoids undefined float-to-u16 conversion after multiple rotations. NaN
converts to the signed-word indefinite result; FPSCR state is not emulated.
