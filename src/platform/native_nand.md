# Native save storage

NativeBoot accepts an optional existing application-owned save directory. Its
NAND service creates only data/ and tmp/ beneath that directory. Virtual /shared2 paths resolve beneath the
same isolated root, never to firmware storage. Relative paths
and virtual /home paths resolve to data/; virtual /tmp resolves to tmp/. No Wii
or old-port save directory is selected implicitly.

The synchronous services used by NANDManagerThread perform real file operations:
create preserves existing files, reads return bytes/EOF, close flushes writers,
and move renames a temporary file into its destination directory. Checks use
available host filesystem space/inodes rather than emulating console quotas.
Host files are private to the process owner; console group permissions are not
separate host identities. Nonzero NAND attributes are rejected.

Paths are bounded to NAND_MAX_PATH and eight components. Dot components,
foreign absolute paths and symlink traversal are rejected. Each of 16 live
handles belongs to its exact NANDFileInfo object; caller integers cannot close
foreign descriptors. Single files are bounded to 16 MiB. Startup/shutdown require
quiescent consumers; shutdown closes remaining owned descriptors.

Host sanitizer and SP tests cover exact binary persistence across service
lifetimes, missing files, access errors, concurrent readers, handle exhaustion,
temporary-banner moves, path containment and partial-start rollback. This is
filesystem service proof, without validation of the game's complete save schema,
power-loss recovery or Wii save compatibility. Read/open/close/seek/length and ordinary write/create/delete/directory completions
use one worker and 32 fixed request slots. A pending command block cannot be
replaced; callbacks may reuse their completed block. Shutdown rejects new work,
drains callbacks and joins before closing descriptors. Callers keep buffers and
blocks alive through completion. Read-safe open is supported; write-safe open
returns ACCESS until a copy/commit transaction is implemented. It never substitutes
an ordinary write for an atomic safe write.

Host sanitizer and SP tests additionally cover callback chains, byte/EOF results,
queue exhaustion, private missing-file errors and repeated service shutdown.
