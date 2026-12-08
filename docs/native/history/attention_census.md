# Attention census: history

What was found, and why the code is the way it is. The module:
`src/native/engine/diagnostics/census/attention_census.h` (native_gate_attention_census, a measurement). What the
census counts and how.

## The question (4 Dec 2026)

A performance question: what does each player's surroundings cost, and what is held at high detail that no player
can see. Every N ticks, from the probe's frame, one walk of the component registry counts every live component
(lifecycle byte `+0xd3` other than 2, dead) by:

- class: its vtable times its attention level (`+0x1ec`, 0..11); the tool names the class from X4.exe's own type
  information;
- sector: its `U::Sector` ancestor (up the `+0x70` parent chain; vtable `0x2b1ea48`) times level; "no sector"
  (clusters, the galaxy, the player's own things, UI elements) is the row with ID 0;
- pair: sector times class, for levels 5..11 only (what an occupied sector holds, and of what kind).

A sector's row carries its portable key (the saved ID; a created sector has none here) and its runtime ID.

The walk reads the registry (the table of `U::ComponentRegistry::Find` `0xced70`) as the join world's bullet walk
does: by slot, so in the order of the runtime IDs (registry map `0x6cf1500`, 32 block pointers at `+0x58`, buckets of three slots of 32 bytes, a slot live when its
flag bits 1 and 4 are set). A parent's sector is cached for its other children.

It only reads: nothing is written, hooked or called. A count takes a few tens of milliseconds (`us=` in the status),
and the tools leave its tick out of the timing. Full tables are counted (`full=classes/sectors/pairs`) and never fail
the gate. `tools/dev/perf_far.py` reads the rows.
