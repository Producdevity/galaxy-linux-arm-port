# Maintaining Petari

The submodule is an unmodified upstream checkout. Compatibility changes are
ordered Git patches listed in `patches/petari/series`; new platform code lives
outside that tree. Never edit the generated source as a durable change.

To update, preserve the last accepted revision and patch series, inspect the
upstream changes, then move the submodule and lock file to the same explicit
commit. Rebase patches against the new source, reviewing conflicts and any
changed data or platform contract. Preparation checks patch preimages and does
not use whitespace relaxation, rejected hunks, or a PowerPC object fallback.
Do not make the normal build fetch or silently move the upstream revision.

Validate native compile/link coverage, resource and save fixtures, allocator
and scheduler tests, then the same target gameplay and transition corpus. A
successful upstream matching build alone does not establish native ARM support.
Commit the pin, lock, reviewed patches and validation results together. Rollback
restores those tracked inputs and regenerates the build tree.

Preparation preserves Petari's Shift-JIS narrow-string execution bytes as
fixed-width octal escapes in generated C/C++ sources. The original build uses
sjiswrap; UTF-8 host execution strings otherwise miss original table entries.
Unicode-prefixed literals and comments remain unchanged. Compiler-backed tests
check actual bytes, escaping and adjacent literal handling. Upstream stays
pristine, and generated-source identity includes this preparation step.
