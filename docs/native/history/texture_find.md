# Texture find: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/render/texture_find.h`. Newest last.

## The cost (6 Dec 2026)

Every UI element with a texture asks for it by path in every UI update (0xb350d0, from the Anark scene's own walk).
The search 0xfef2f0 normalises the path, hashes it (FNV), then looks through the texture table from its start, 0x58
bytes an entry, for the entry with that hash: one cache miss after another. Stack samples of a two-player battle put
it at 0.6 ms of the simulation thread's step with no menu open.

## The remembered place

The place where a hash was found last is tried first. When that place is in the table's range and holds the same
hash, the search goes on from that entry as if it had just come to it (X4 compares the names next). Anything else is
X4's search from the start. The table holds a hash once: a name whose hash is taken is kept under the next free one
(0xfef550 looks it up that way), so the entry with the hash is the one X4's search stops at. The places table has 4096
slots indexed by the low 12 bits of the hash.

## Two sites

The code around both sites is compared byte by byte (the same bytes in both X4 builds; no address inside them).
- 0xfef4c7 (`mov ebp,[r15+0x104350]`, the table's count, in front of the loop) jumps to the look stub. A hit goes on
  at 0xfef522 (an entry with the hash: rcx the entry, ebx its place); a miss at 0xfef4d0 (the search from the start).
- 0xfef558 (`cmp ebx,0xffffff`, the entry found) jumps to the note stub, which stores the place and repeats X4's
  compare; it goes on at 0xfef4f5 (none) or 0xfef560 (found).
The stubs use registers the function does not need there (rax, rcx, rdx, rbx) and no stack. The note is installed
first: a look without places misses, which is X4's own search.

## Safety

The sites are written with every other thread suspended and none inside them (retried up to 200 times), and restored
at the stop. Other modules' pins read X4's original bytes through this module's unpatch copy (fp_patch_view). The
sites are checked at every gate tick: a changed site is counted (failures=) and nothing stops, because only this
client's picture speed depends on it. The stub pages are never freed, since a thread may still be inside a stub.

Status TEXTURE_FIND: installed, intact, stage, hits (searches that began at the right entry), misses, failures, busy,
restored.

## Default

The first comment said off until proven live; it has since become a session default (on).
