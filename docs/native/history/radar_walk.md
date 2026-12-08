# Radar walk: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/radar_walk.h`. Newest last.

## 2026-12-06: why

The Gravidar's sector scan gathers a zone's radar objects by walking the zone's published view cache (the bank off
the MoveWorker: a child vector per object), asking two filters about every child. X4's walk (`0x85dbe0`, arguments
component, vector, accept filter, descend filter, clear) is called once for each child of the zone. In a two-player
battle on the hotfix build, stack samples of the radar thread put that walk at 2.4 of the thread's 5.1 ms per step,
nearly all of it three loads that miss every cache: a child's vtable (1.4 ms), its own child vector, and that
vector's entries.

## How the copy keeps the answer

The one call goes to the same walk, written so that the processor fetches ahead: while one child is looked at, the
first lines of the children a few places on are on their way, then their child vectors, then those vectors' first
entries. Every prefetched load is one the walk makes itself a moment later. The filters are X4's, asked through their
vtables, the same questions in the same order; accepted objects go into X4's vector the same way, with X4's own growth
function when it is full. So the vector is the same, and with it everything the scan does. The descend filter's byte
at +8 says whether it is asked before the accept filter (and drops the child) or after it (its children only).

'check' lets X4's own walk fill the vector and this walk fill a vector of its own, and compares the two; a
difference counts (bad=) and ends the module's use for the session.

## The site and the pin

The call's five bytes are replaced by one compare-and-swap with a call to a jump page allocated within 2 GB of the
site (`jmp [rip]`, no frame of its own). The walk's code is pinned by a SHA-256 taken with its three addresses (the
two view-bank words and the growth function) zeroed, so the pin is the same in both X4 builds and needs no row of the
build table; the code also checks that the three addresses are the ones this module uses. The SHA is written in two
halves because the build table's tool treats a whole 64-hex string as a pin of the image. Other modules' pins read
X4's bytes through the shared copy helpers. The site is checked at every gate tick: a changed site ends nothing
(nothing simulated depends on who walks); it is counted (failures=). At the stop X4's call goes back; the page stays,
because the radar thread may still be in the walk.

## 2026-12-06: on by default

Proven live and turned on in the session defaults together with the other speed switches.
