# Status row cut: history

Why a status row that does not fit is cut instead of nil, and how the buffers were sized. The module:
`diagnostics/status_row.h` (old `lockstep_status_row.h`); its tests: `diagnostics/tests/test_status_row.h` and the
test program's wide snprintf `diagnostics/tests/test_wide_snprintf.h`.

## A long row stopped a client (4 Dec 2026)

A status method builds its row in a fixed buffer, and its builder answers 0 when the row does not fit. The method then
gave Lua nil. The probe asks most rows through `ticklog.status` with a "missing" text, which is an assert: nil there is
an error in the probe's frame, and the probe stops the session. So a row that grew past its buffer (one more player,
one more counter after a merge, a long game's digits) stopped that client at its next status tick, for one line of the
log. It was found when the merged release's C tests failed on a 512-byte test buffer for the pilot death row; the live
buffers were larger, so no game stopped. The rows nearest their buffers in live logs were WEAPON_FIRE_RNG (455 of 512
bytes), UI_LAZY (252 of 384) and REGION_CAMERA (2,026 of 3,072).

## The rule (5 Dec 2026)

At the method (the Lua side stays as it was): the buffer's first byte is cleared before the builder runs, and
`srow_done` takes the builder's answer.
- 1..capacity-1: the row, as before.
- The buffer is used up (the builder wrote to its last byte because snprintf cut the text there, or it answered a
  length that does not fit, as builders that return snprintf's own count do): the row is cut. What stands is kept, its
  end becomes " ...CUT", the cut is counted by method name, and the method gives that text. The probe writes one ERROR
  row per name (STATUS_ROW_CUT): loud in a test's log, nothing a player's game stops for.
- Anything else that is 0 (nothing written because the module is not armed or this is not the UI thread, or a part
  failed with room left): nil, as before. That is not a size question.

A cut row's front holds what the tools read first (stage, why, failures). The fields behind the cut are missing, so a
tool reading one of them finds none, as with nil.

## Overruns closed on the way

The methods whose builders return snprintf's own count pushed that many bytes without a look at the buffer's size
(worker_layout_status, anim_listeners_status): a row that outgrew its buffer would have been read past the stack
buffer. speech_local_status appended the input feedback's part after the speech part and gave nil when that part did
not fit; the rule now comes after both parts. scan_long_status and scan_mode_status appended a text per player to a
local buffer without a look at its end, a write past it at the formats' widest values; both appends are bounded.

## The buffers

Every method the probe asks holds its row with every integer of its formats at its type's widest value and eight
pilot slots (the status row test); 34 buffers grew for that, most of them four times. The test's limit: the lists are
as the test program starts them (the weapon shot list and the aim joints are filled; an empty list adds nothing), so a
row with a long list in a real game can still be cut. That is what the rule is for. The modules whose rows are nil
while not armed are armed for that pass, and the test fails on a row it could not measure. Since then each new status
method joins the test's list when it lands (for example the field scan's row at 1,536 bytes, its widest 1,435; the
effects clock's row cut by the rule at 2,048).

## The status builder (8 Dec 2026)

The builder (`diagnostics/status_builder.h`) writes a row field by field, byte for byte what one snprintf gave, also
when the buffer cuts it: it fills the buffer to its last byte and answers 0. `srow_done` reads the cut from that last
byte, so the rule works unchanged for converted rows.

## Tests

Synthetic: `diagnostics/tests/test_status_row.h` (the rule; every probed row at its formats' widest values, eight
slots); `tests/test_native_gate_status_rows.py` (every method the probe asks through `ticklog.status` goes through
`srow_done`, and the probe's row for a cut). Not tested in a running game: no live row has been cut yet.
