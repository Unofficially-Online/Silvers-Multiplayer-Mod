# Status builder: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/status_builder.h`, its
tests `diagnostics/tests/test_status_builder.h`, and the proof tool `tools/dev/native_status_convert.py`. Newest last.

## Why a builder

The gate's status rows (the probe's `ticklog.status` rows, the census rows, the event rows) were built by one
`snprintf` per row: formats of up to 400 characters with 20 and more key=value pairs, an argument list of the same
length with a cast on most values, and constant values written into the format text. Which value belongs to which key
could only be found by counting. The survey of the engine (December 2026) found 568 functions that build such rows,
1,194 `snprintf` calls, 8,756 fields and 41 conversion forms.

The builder writes one field per call: `status_u64(&row, "calls", calls)`. The key stands beside its value and the
value's type is in the function's name, so the casts go.

## Why the output stays byte for byte the same

Tools and tests parse the rows, so the text may not change, also not when a buffer cuts a row:
`diagnostics/status_row.h` tells a cut row by its buffer's last byte. Every value is written by `snprintf` with the same
conversion the old format had, at the end of the row with the room that is left, and literal text is copied the way
`snprintf` copies it: at most the room less one byte, then the ending 0. A row cut by its buffer therefore holds the
same bytes as the one `snprintf` gave. The values go through `snprintf` itself (not `vsnprintf`) so that the test
program's widest-value `snprintf` (`diagnostics/tests/test_wide_snprintf.h`) still measures every row at its worst case.

Each status function keeps the answer it gave: `status_end` (the length, 0 when cut: most functions),
`status_end_or_negative` (-1 when cut) and `status_length` (the full length, as `snprintf` answers).

## The proof of a conversion

`diagnostics/tests/test_status_dump.h` calls every row function of the gate (481 functions, 1,253 calls with their indexes,
slots and records; `diagnostics/tests/test_status_dump_list.h` is generated) and every Lua method the probe asks, each whole and
cut at half its length, with the test program's `snprintf` as it is and at its widest, and writes the rows to a file.
`native_status_convert.py compare` takes two runs before a change and one after: a row must be byte for byte the same;
the few rows that carry a clock or an address (they differ between two runs of one program) must be the same in every
token the two before-runs agree on.
