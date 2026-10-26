# Embedded startup resources

`EmbeddedAssets` reads the three user-supplied files produced by
`tools/extract_embedded_assets.py`. Sizes come from pinned RMGE01 symbols:
480-byte StoryProgressTable, 3,360-byte GalaxyInfoTable and 39,616-byte
ErrorMessageArchive. Original data is never generated into a C++ header or
linked into the port. The runtime checks regular files, exact extents and BCSV/
RARC structure; the extraction tool verifies the original executable's hash.

The bootstrap owner constructs one instance before game initialization, calls
`start_embedded_assets`, and retains it until all table/archive borrowers are
quiescent. Unmount borrowed archives before `stop_embedded_assets` and storage
destruction. Startup is transactional, duplicate installation fails, and game
access before installation fails explicitly. Destruction while installed aborts.
The fixed buffers occupy 43,456 bytes, without another archive copy.

Patch0032 replaces generated-data symbols with explicit accessors and propagates
known lengths through JMapInfo and the FileUtil/FileLoader/ArchiveHolder chain.
Actual galaxy-sort/progression lookups and bounded ArchiveHolder publication
passed host sanitizers and H700 tests with original extracted data. All13 changed
translation units compile on host and AArch64. This verifies startup resource
callers, not execution of GameSystemObjHolder or a complete game boot.
