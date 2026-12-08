# diagnostics: measuring, never changing

Rows, watches and traces for finding desyncs and stalls. None of them changes the simulation; most are off by default.

- top: the status row (`status_row.h`), the crash note and the counting allocator (`mem_count.h`)
- `census/` counts of what the world holds; `watches/` hardware and per-step watches; `traces/` call and value traces
- `transitions/` native controller transitions and the get-up fixture; `world_trace/` the imported world's motion,
  queue, actions and values (`world_position/`: the position receipts)

Tests of each folder are in its `tests/`; the script-facing functions (`gate.*`) of its modules in its `lua/`
(a module split into parts keeps them in its parts folder).
