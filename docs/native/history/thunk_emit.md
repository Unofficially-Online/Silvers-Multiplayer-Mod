# Thunk emit: history

What was found, and why the code is the way it is. The module: `src/native/engine/x4/thunk_emit.h` (was
`lockstep_thunk_emit.h`). Newest last.

## Every region emitted before the first entry
The page is filled once, before it turns execute-read and before any X4 entry is redirected to it (thunk_page). The
copied prefix bytes come from the recipe table (pinned instruction sequences), never from a read of an X4 entry that
another hook might already have patched. Each feature still pins the full function when it installs. Emitting does
not enable a feature, take X4's locks or register unwind data.

## Slots added in free ranges
Slots were added over time in ranges that were free: 48..63 the range finds' result store (40..127 had been unowned
between the path release pointer and the AI stub), 64..127 four hot-join hooks, 144..191 the join import's node hooks
(the AI stub's unused rest), 272..287 the script reference writers, 448..511 created identities, 992..1023 the
census-zone Gravidar applies and the joiner's decimal parser, 2976..3071 the census-zone attribution. The ranges
2752..2975 are written by their own modules (world wait, transition, player origin).

## The jump back uses r11
A copied prologue that moves the stack jumps back into X4 with `mov r11, target; jmp r11` (13 bytes), not
`jmp [rip]`: r11 is no argument and has no incoming use in these pinned X4 functions, and the unwinder would take an
`ff 25` jump for a tail epilogue while the copied stack adjustments are still in effect (see thunk_unwind).

## Register conventions at two sites
The rotation tail stub passes the Agent (RDI at the site) in R8 and the movement XML (R13) in R9. The position radius
stub passes X4's resolver output (RAX) in R9.
