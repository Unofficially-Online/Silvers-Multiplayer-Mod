# Local audio: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/local_audio.h`. Items A1..A3 of
docs/P1_ONLY_CONTENT.md. Newest last.

## Why (3 Dec 2026)

In a playtest a player away from player 1 saw and heard a region (a nebula with its own ambience) wrong: the music
and the ambience were player 1's.

## X4's music system (9.00, read in the image)

X4 plays its music and its region ambience through one music system per PC, the music state `[0x6cf2218]`, with one
call: `0x14f2cd0(state, mode, &FNV hash of a track or an ambience id)`. Its callers:

| Caller | What |
|---|---|
| U::Player::vfunc674 0x7113e0 (Player::Move) | the region ambience (0x3bd520 picks the strongest AmbientSoundField at the player's position; modes 0/1 at 0x711f1b / 0x711ff8) and the combat and interior edges (modes 3/4 at 0x713182 / 0x7131be) |
| the combat check 0x70d280 (0x70d9fe, 0x70db20) and its music step 0x70d0e0 (0x70d1b2) | combat music |
| U::Player::vfunc113 0x703da0, an event on the player itself | the cluster music: mode 2 at 0x703e3e, from the first class 0x57 parent that passes StaticComponentCheckerByHasMusic (0x31b4bd8), its macro data 0x7aeaa0 +0x328; in modes 4/5 the fight-music edges 0x70d070 (mode 8, 0x70d099) and 0x70d210 (mode 6, 0x70d239) |
| U::Player::vfunc587 0x702b10 | mode 4 at 0x702c2c, the interior edge's reset |
| the UI (StartIntroAnimation, StopStartMenuBGMusic, PlayCredits, 0xac515d), MD's MusicAction (0xc1dc37, 0xc1dc9e), XSfx itself (0x14e9e8d) | not about a player; MD's music for an owned cue is already kept to its owner by md_presentation |

The Player calls are about whoever X4 moves: X4's own player (slot 1's, outside every scope) and, inside slot k's
scope on every client, a seated slot's player P_k (its Move runs there: pilot_foot_body's move). So every client's
music system took every player's ambience and combat commands, the last one winning. The cluster music was always
player 1's: P_k never gets vfunc113, because it is in no child list.

## The music filter

On every client the music call's entry (its first instruction, `mov [rsp+8],rbx`, moved to a trampoline on the
module's own near page) goes through `laud_music_entry`. A call from one of the eleven Player sites (known by its
return address) is about the slot whose scope is open; inside this client's presentation scope it is this client's
own; otherwise slot 1's. It reaches the music system only when that slot is this client's own. Every other call (UI,
MD, XSfx) passes as it came.

On a client of slot k >= 2, every gate frame on the frame thread, before X4's frame, the module repeats X4's cluster
walk for P_k (up its +0x70 parents to the first class 0x57 space with music, that space's music id). When it
changed, it makes X4's music call with mode 2 as vfunc113 does, through the trampoline so it is not filtered. The
fight-music edges of vfunc113 are not made for P_k (open item in docs/P1_ONLY_CONTENT.md).

Cost to the simulation: nothing. The music state is already each client's own (real-time holds, the UI and MD music),
and the combat check that reads its mode draws presentation words (present_rng's combat word).

## The collect sound (item A3)

Collectable::vfunc539 0x3cbba0 runs on the simulation thread when a collector touches a drop. When the collector is
X4's player's controlled ship (0x9f9250, slot 1's), it starts "collect_drop" (the sound start 0x14e8ec0 called at
0x3cbdc3; a 2D sound from the manager `[0x6cf15b8]`, no emitter), then takes the drop (vtable +0x2168, called at
0x3cbdd1). Client k heard player 1's pick-ups and never its own.

The sound's call now goes to `laud_collect_sound`, which starts it only on the client whose slot the collector is
(slot 1, or the slot whose scope is open). The take's call goes to `laud_collect_take`: on a client of slot k >= 2
whose seated ship is the collector (not X4's player's), the same sound with X4's own arguments (0x3cbd59..0x3cbdc3)
starts there, then X4's take runs as it came. Only sounds differ per client: their draws are the sound system's own
words (native_gate_sound_rng 'split'); the take and everything else run on every client alike. The sound's id is
X4's FNV over "collect_drop" (64-bit products with the 32-bit FNV-1 constants, as 0x3cbcdd..0x3cbd57 computes it).

## Pins and failure handling

The arming refuses unless these match the pinned 9.00 bytes: the music function (0x914 bytes) and its first
instruction, every Player site's call to it, Collectable::vfunc539 (0x262 bytes, both call sites inside it), the
cluster data lookup 0x7aeaa0, 0x9f9250's first bytes, the sound start (shared with pilot_present's pin) and the id
text. Each patched site lies inside one 16-byte block, so one compare-and-swap writes it. The patches are installed
by `gate.local_audio(1)` before the first tick on the frame thread, checked every gate frame (stop 256) and restored
at the stop. A fault in the cluster walk ends the walk on this client (walk_faults), not the session.
