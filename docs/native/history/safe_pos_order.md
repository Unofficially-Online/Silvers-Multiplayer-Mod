# Safe position order: history

The module: `determinism/flight/safe_pos_order.h` (before the move `lockstep_safe_pos_order.h`). Newest last.

## 2026-11-06: the box order of a cache is its history
The GetSafePos solver (rcx the boxes vector, rdx the point, xmm2 the radius, r9 the direction, then a5, a word it
never reads, the allow-y byte, the move direction and a9; see `safe_pos.h`) absorbs the boxes it is given one at a
time in vector order. Each absorbed box is united into a world bound (its rounding depends on the order), the point
is pushed out of that bound from the start point again, and the box is swapped with the last one in place before the
scan starts over. The same boxes in another order give a point 1 to 3 ulps apart.

Its callers pass a cache kept on the space object: `Sector::GetSafePos` builds `[sector+0x3d0]` once, while it is
null (from the sector's children), and a copy at `[sector+0x3d8]` that another function extends when
`[sector+0x440]` is set; the constructor is the only other writer. `Zone::GetSafePos` passes the zone's. So a cache's
order is the order it was built in, permuted by every get_safe_pos since. A hot joiner builds its caches after its
load and never ran the session's earlier calls: in a hot-join test, `move.generic`'s get_safe_pos point for one ship
was 2 ulps apart on the joiner at tick 1049, the start of a long-soak divergence, while every published pose it
composed with was equal.

The module sorts the boxes by the bytes the solver reads (`+0x00..+0x23` and `+0x30..+0x6f`; `+0x24..+0x2f` are
padding) at the solver's entry and then runs X4's solver, so its result depends only on the set of boxes, not on any
history. Boxes equal in those bytes are interchangeable to the solver. Every peer must arm it from boot. The sort is an
insertion sort: stable and free of allocation, for vectors of a few hundred boxes.

The entry: the solver begins `mov rax,rsp; mov [rax+0x18],rbx` (7 bytes, no RIP-relative operand). Its first five
bytes become a `jmp rel32` to a stub on our page (`jmp [rip]` to the hook); the trampoline replays the 7 bytes and
jumps back after them (the scheme of the safe-pos redirect FR27). The page lies within 2 GB of the entry. The pins:
the solver's bytes through the original-byte view, and the entry raw. While installed, reads through `hash_ok`,
`read_local` and the sampler see the original entry, so other pins over the solver pass. FR27's solver redirect and
the step chain's entry hook check the raw entry and refuse while this module holds it; this module refuses an entry
that is not original. It is armed on the UI thread before the first admitted frame, installed and restored with every
other thread suspended (portable math's freeze) and none inside the 5-byte window. Each gate tick checks the entry and
the page; any change stops the gate (reason 197). Windows only.

## 2026-11-06: SAFE_POS_DUMP
`native_gate_safe_pos_dump = {from, to}`: every solver call while the tick lies in [from, to] writes one row: the
tick, a sequence number, the thread, the caller (return address less the image), the radius, a5, the allow-y byte,
a9, the move direction (`-` when null), the point before and after, the direction, n and the boxes as given (before
any sort; padding zeroed; `boxes=over` past 512 boxes). Rows collect under a lock and go to the crash-notes sink at
the next gate tick. The hook then runs without sorting unless the order switch is set too.

## Status
It stays out of the session defaults (EXCLUDED) until a long hot-join soak compares runs with and without it.
