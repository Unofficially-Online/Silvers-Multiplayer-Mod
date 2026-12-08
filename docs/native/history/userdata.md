# Userdata view: history

What was found about X4's profile userdata in a multiplayer session, the X4 mechanism, and why the module is the way
it is. The module: `src/native/engine/session/userdata.h`. Oldest first.

## Where X4 keeps userdata

X4 keeps a profile's userdata (userdata.xml: unlocks, Timelines progress, MD stats counts for custom starts) in two
documents of the object at `[0x6cf1520]`: `+0x178` and `+0x1a8`. X4's lookup `0x1229060` takes {flags, document,
document}. `GetUserData` asks `+0x178`; `GetUserDataSigned` and MD's `userdatasigned` ask both.

A document's root element is at `+0x28`, and its children vector at root `+0xd0`: inline while its capacity word
`+0x20` is 4, else a pointer, with the count at `+0x28`. A child's name is at `+0x10` (char*) and its value at `+0x18`
(an MSVC std::string*, its text inline below 16 bytes of capacity).

Who touches them:
- MD reads them (`userdata.<key>`, conditions of static cues at `md.Setup.Start`: the Timelines rewards).
- MD writes them (`set_userdata`, `remove_userdata`, `set_value userdata.<key>`: X4's set `0x1265170` and remove
  `0x1265360`).
- The UI's menus write them through the export `SetUserData` (chat read marks, `*_ui_read`, `tutorial_started_from`,
  and more).
- X4's own code reads a few (limited blueprints).

## Why one table (5 Dec 2026)

Each client's X4 loads its own profile's userdata, and nothing kept it equal. A hot joiner started without the keys
the session's MD had written (the HQ signal leak story key), a menu's write reached MD on one client only, and a
non-fresh profile's Timelines keys would fire X4's static reward cues on one client. The module came as step 4 of
the Timelines rewards per player, on by default.

## How

- Canonical: at the arming, before the snapshot load, every key of both documents moves into this client's UI
  shadow and out of X4's documents (X4's remove). The canonical table starts empty on every client and holds what MD
  writes in the session, the same on every client. MD's writes are X4's own, unchanged. Where a key is in both
  documents, the shadow keeps document A's value.
- UI: the UI's `SetUserData`, `GetUserData` and `GetUserDataSigned` use the shadow. LuaJIT's FFI resolves them through
  the export table, so the three entries point at jumps on a page of ours within 4 GB above the image. A menu's write
  stays on its client; a menu's read sees the shadow first, then X4's documents.
- Of the keys menus write, MD reads three: `tutorial_started_from` and `timelines_player_character_macro` at the
  tutorials' end, `timelines_hub_player_isfemale` in the Timelines hub. They matter only in game starts a session cannot
  host. Each write of one is counted (`sim_writes`, `last_sim`), so a future reach shows. The list is the audit of
  5 Dec, X4 9.00 with every DLC.
- Join: the saver's documents ride the join package (the probe's 'userdata' provider), and the joiner's become exactly
  those at its admission, before its first tick: its own load's keys go, the session's come.
- Timelines: their keys are never in the canonical table, because no session MD writes them, so X4's own static
  reward cues see no value on any client. The per-player rewards are ours (tools/dev/native_gate_timelines.py).

## Pins and the export entries

The arming is refused unless X4's lookup, set and remove and the three exports' bodies match their pins, and each
export table entry holds the running build's RVA of its export (not a 9.00 one: the loader's). At every gate tick each
entry must still hold our jump (stop 147). At the stop the entries are put back; the shadow stays the UI's, and X4's
documents are not refilled.

The native image test checks that `GetUserData` loads the object at `0x6cf1520` (`mov rax, [rip+d32]` at `+0x47`) and
adds `0x178` (at `+0x53`).
