# Native camera animations

CANM and CKAN remain canonical in archives. The native adapter validates header,
component spans, finite values and ordered key times before allocating a separate
native image. All scalar fields and float bits convert explicitly. Its allocation
belongs to the camera's game heap; replacement frees the old image, and bulk heap
disposal needs no host metadata cleanup. Input resources remain unchanged.

The primary linear/Hermite accessors consume that native image. Key lookup keeps
the last interpolation segment at the final key instead of reading the following
nonexistent segment. Null frame-count queries retain their primary behavior.

Host ASan/UBSan tests cover bounds, transactional allocation failure, exact field
conversion and primary accessor samples including endpoints. The original corpus
contains 190 animations across 2,228 RARC archives; first, middle and final samples
pass. H700 tests also cover both opening camera resources. These are component
checks; full camera transitions and game playback require separate device proof.
