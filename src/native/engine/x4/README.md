# x4: the X4 library

Everything the gate knows about X4.exe, by X4 class: value handles for X4's objects, getters for their fields,
wrappers for X4's own functions, the named functions modules depend on (with their fingerprints), and the facts of
patch sites. Modules use these names; they never hold a pointer into X4 or write an X4 address.

- `x4.h` the umbrella, included by the gate unit right after `x4/builds.h`, before every module.
- `core.h` the shapes of facts (`x4_function`, `x4_site`), read results (`x4_u8`, `x4_i32`, `x4_u64`, ...), reads.
- `data/` the facts, one line each by class (`data/README.md`); `generated/facts.h` is written from them by
  `tools/dev/x4_facts.py`: handles, constants, functions and sites, read-into accessors, value getters, the bridge
  for code not converted yet. Addresses are X4 9.00 RVAs; `x4/builds.h` maps them per build.
- One file per class or area for what is more than a fact: `component.h`, `universe.h`, `player.h`,
  `registry.h`, `camera.h`, `code.h`.
- The patch mechanics: `builds.h`, `build_table.h` (generated), `thunk_*.h`, `unwind.h`, `code_protect.h`, `tls.h`;
  `lua/` their script-facing functions (`gate.*`).

Depends on: the gate's core (`read_local`, `hash_ok`, `X4P`/`X4R`). Used by: every module. Rules:
docs/NATIVE-SOURCE-LAYOUT.md section 5.
