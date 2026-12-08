# Cue name: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/md/cue_name.h`. Newest last.

## 2026-10-30: shared with the Linux gate
The MD cue naming moved into one file shared by the Windows and Linux gates (the Linux gate's MD cue delay port).

## 2026-11-01: names from the cue's own fields
A static cue's name is its path "<script>.<root>.<...>.<cue>": its MD script's name and the own name of every static
cue from its root (parent 0) down to it. The fields, as the pinned code writes them (the static cue from XML, a library
user's sub-cue copy, the MD cue import and its second pass, the MD script from XML and from a save):
- cue +0xc8: its own name, a std::string (a library copy: its library cue's). The loader refuses an unnamed and a
  duplicate cue, so roots and siblings have distinct names and the path names every static cue.
- cue +0x150: its MD script (a copy: its parent's); the script's name is the std::string at +0x18.
- cue +0x158: its parent (0 for a root; also a library nested in a cue's cues).
- cue +0x160: its static cue (a static cue: itself).
- cue +0x190: its sub-cues by slot (only needed for a nameless cue below a root, which the loader does not make:
  "#<slot>").

This replaced the walk of the script's name map (+0x60, name to cue, a library copy entered as "<user>.<sub>"). In key
order with a budget of 8,192 steps the walk found only the first ~2,700 keys, while the large story scripts hold
2,900-4,400, so the Start/Setup/... cues of six story scripts read as unnamed and their draws stayed unkeyed. A root's
name is the same as the map's; a cue below a root now carries its ancestors, which also tells a library copy from its
library cue and from another user's copy.

Two forms: the key (FNV-1a 64 of the raw text: the hot join's static key) and the text with each name percent-encoded
('.' separates the levels) for the modules, whose keys hash that text. Neither holds an address: every client reads the
names its own loader built. A level that is not as expected is refused, loudly (the check and its fields; the join's
refusal detail, cue_refused= and cue_refusal= in the SCRIPT_RNG and MD_RESUME_RNG rows), never guessed.

Every read goes through a reader passed in: read_local for the trace modules, the script RNG's cheaper guarded copy on
its hot path, the join's own reader.

## 2026-12-02: both X4 builds
The pins and the MD::Cue vtable map to the hotfix build through the build table.
