# Native J3D animation resources

The loader normalizes the pinned J3D1 animation schemas into runtime-owned
storage; it never patches canonical archive bytes. Serialized offsets remain
u32, while vertex-color index records use separate native pointer tables.
Numeric arrays and name tables are converted with physical extent and declared
sample-count checks. The animation retains its storage after the input is freed;
failed construction releases partially built objects. Pointer-only entry requires
an exact live archive member or expandable-heap allocation.

Actual SDK transform and vertex-color consumers are tested, including signed
Hermite midpoints, malformed offsets and failure cleanup. The original Mario
animation archives provide 533 additional BCK/BTK/BTP samples for host/H700
loading and first-joint evaluation. These checks do not prove the complete J3D
model loader, rendered animation, numerical identity to every Gekko operation,
or game boot. Canonical bytes and game transforms are not reduced in precision.

Original final blocks can claim a few padding bytes beyond the physical file.
The native reader bounds final padding to 31 bytes and rewrites the runtime
block extent; sample/table checks still use only bytes present in the file.
The ObjectData corpus contains 4,752 accepted animations across 1,844 archives.

The disposer anchor follows the scene heap. Payloads and parser allocations use
host storage so native copies do not consume the fixed game-resource budget.
Consumers must not outlive the scene heap. Repeated heap disposal and all 531
MarioAnime loader calls pass on host and SP; animation sample precision is unchanged.
