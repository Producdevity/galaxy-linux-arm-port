# Native wave-bank resources

`galaxy_wsys` reads the pinned Petari WSYS layout from bounded big-endian bytes.
It validates root/table offsets, declared size, group/wave counts, filenames and
sample-rate values before allocating game objects. Signed history and loop
fields retain their original bit patterns. Counts fit the primary bank's 16-bit
wave-table count and 32-bit archive-load mask.

The native JASWSParser entry points populate the original JASSimpleWaveBank or
JASBasicWaveBank classes on the requested JKR heap. One archive selects the simple
bank, as upstream does. Sample bytes remain in the original AW files. The primary
DVD/ARAM loader owns actual loading, completion and readiness; parsing metadata
does not mark an archive loaded or implement DSP sample decoding.

A synchronous BAA parse exposes its live bounded parent through AudioResourceScope.
Nested scopes retain their enclosing sources; leaving the parse removes access.
Other unsized callers require an exact live resource/allocation recognized by the
native archive service. No raw WSYS pointer is retained in a constructed bank.
Callers must keep the source immutable while parsing and the destination heap
alive while using or deleting the bank. Existing primary heap OOM and bank/ARAM
lifetime rules still apply.

The native test constructs real primary banks with unloaded archives, checks all
wave fields and malformed-resource rejection, and optionally validates original
WSYS commands with `--corpus SMR.szs`. It does not establish archive playback,
active DSP correctness or complete game startup.
