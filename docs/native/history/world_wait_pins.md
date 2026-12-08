# World wait pins: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/scripts/world_wait_pins.h`. Newest last.

## 2026-10-27: whole functions, never called
The hook relies on what X4 does inside the importer and the Wait's restore, so the arm checks whole functions,
including the saved-version store and the exact importer call. None of the pinned functions is called by the gate.

## 2026-10-27: the saved time reader
The selected-Wait manifest carries saved times as X4's own reader produces them. The pins cover that reader: the
XML attribute reader, the complete decimal parser with its jump tables, the ASCII digit classifier, and the four
binary64 constants it computes with (10.0, 48.0, 0.1 and 1.0).

## 2026-12-02: both X4 builds
The table is mapped to the hotfix build through the build table.
