# Join sref: history

Why a joiner's script positions and rotations are corrected after its load. The module:
`src/native/engine/session/join/join_sref.h`. Oldest first.

## How X4 keeps and saves them

A script's position and rotation values live outside the scripts, in two process-wide lists of counted nodes (`0x50`
bytes: the count at `+0`, the list's links at `+8` / `+0x10`, the value at `+0x20`: a position's four floats, a
rotation's three matrix rows of four; the rotation list's head is the pointer at `0x6cf2888`). The save writes them in
its `<script><refs>` tables, one `<ref>` each, and not as they are. A rotation is written as yaw, pitch and roll in
degrees taken from the matrix (`0x136bc0`: atan2f, asinf, times 57.29578). Of both kinds only the attributes that are
0.0001 or more away from the default are written (`0x1369c0` for a position). The load builds the value again from
the text (`0x49cbb0`, `0x492ce0`). A matrix does not come back with the same bits, and a pitch below 0.0001 degrees or
a coordinate below 0.1 mm comes back as 0.

## Where it showed (18 Nov 2026)

In late joins: `move.gate` works out a ship's place and rotation behind the gate (`$destzonepos`, `$exitrot`), waits
six to eight seconds and warps the ship there. A ship in that wait at the join tick took the session's rotation on
the session and the save's on the joiner. After the warp its rows differed in the last bits of three matrix elements
(a yaw 2.4e-7 rad apart, the position equal), its whole fleet followed it, and the census counted 44 ships in
different motion 550 ticks after the join. In one join the session held 965 rotations and the save named 727; 275 of
the joiner's were within 1e-6 of a session rotation without being it.

## How it works

While its join save runs, the saver notes every value the two `<ref>` writers are given (their calls at `0xcbee23` and
`0xcbede9`, in the order the save writes them). The package carries the notes (section SREF, version 13). The joiner's
two `<ref>` readers (the calls at `0xcc08b0` and `0xcc089f`, in the order the load reads them) put the session's bits
where the text's value went. The order is the file's on both sides. Each value is checked against the one the text
gave (a rotation's elements within 1e-3; a position within 0.2 mm plus 1e-5 of the coordinate). A note that does not
fit is searched for up to 16 notes ahead of its kind, so a `<ref>` that one side leaves out costs that one value and no
more. Nothing is written when no note fits. The four calls go through one thunk slot; the hook tells them apart by
their return address.

## Status

`JOIN_STATUS sref=` counts: on, the package's notes, rotations read and changed, positions read and changed, values
with no fitting note, values past the last note, notes skipped; `sref_cap=` the notes of this client's last join save.
