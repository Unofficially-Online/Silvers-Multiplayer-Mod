# Rust in the gate DLL

New native modules are written in Rust; existing C modules are ported only when next touched in substance
(the language decision, RESHAPE rule 8). This page is the foundation every Rust module stands on: how the Rust is
linked into `x4lan_gate_64.dll`, how a new module is added, built and tested, what it may and may not do, and when
a C module is ported. The worked example is the port of view points (its own batch after this foundation), which
passes the C module's gate tests and prints the same bytes.

**Two rules, each found by a test that failed:**
1. **Every Rust change runs in release AND in debug**: `build_native_gate.py --test --rust` (optimised C, release
   Rust) on both X4 images, and the fast pre-check with `X4MP_TG_RUST` set (-O0 C, debug Rust). The release build
   once hid a register bug in inline assembly that the debug build faulted on at once.
2. **Every static shared with C is 16-byte aligned** (`x4::Global<T>`, `x4::global::Table<T>`, `x4::sync::Lock`):
   clang assumes a C global array of 16 bytes or more is 16-aligned and clears or copies it with `movaps`; an
   8-aligned Rust array faulted in a C memset.

## How it is put together

```
src/native/rust/                 one cargo workspace, its own (not src/rust's)
  rust-toolchain.toml            the pinned compiler (1.94.1, x86_64-pc-windows-msvc, rustfmt, clippy)
  Cargo.toml                     panic = "abort" in every profile, overflow checks off (C's wrapping)
  x4/                            the audited core: every unsafe line of the gate's Rust
  <folder>/<module>/             a module: safe Rust on the core, at its purpose path (determinism/attention/...)
  gate/                          the one static library the C build links: x4mp_gate.lib
src/native/engine/x4/rust_bridge.h      what the Rust core calls in the C unit (x4c_*), only with -DX4_RUST_BRIDGE
```

- Modules sit in the same purpose tree as the C engine (docs/NATIVE-SOURCE-LAYOUT.md): a reader finds a module by
  purpose, whatever its language.
- The library is `no_std` and `panic = "abort"`: no Rust runtime, no allocator, no unwinder, nothing to initialise.
  A panic ends the process at once with `__fastfail(FAST_FAIL_FATAL_APP_EXIT)`, as a failed C assert would.
- cargo builds it for `x86_64-pc-windows-msvc` (the only Windows target installed); zig cc's lld links the COFF
  archive into the DLL and into every test program. Unused members are not linked. The one link fix: Rust's MSVC
  target references `_fltused`, which MinGW does not define; `gate` defines it.
- Windows calls are declared by hand in `x4/src/os.rs` (no crate, no import library: the C link has kernel32).
- The C-only build is unchanged: without `--rust` the bridge is not compiled and the DLL's stamp-free code digest is
  the same as before the Rust was added.

## Build and test

```
python tools/dev/build_native_gate.py --zig <zig 0.15.2> --rust
python tools/dev/build_native_gate.py --zig <zig 0.15.2> --rust --test --native-image <X4.exe>
```

`--rust` runs `cargo build --release --locked` in `src/native/rust` (CARGO_TARGET_DIR from the environment, else
`.local/cargo-target`), then adds `-DX4_RUST_BRIDGE x4mp_gate.lib` to every compile. A module switch
(`--rust-<module>`) implies `--rust` and adds the module's define. With `--test` it also builds and runs
`test_x4_rust.exe`: the core's hard parts (the guarded copy against read_local, the entry thunk, musl's atan2
against portable_math bit for bit, read and fault costs). A port adds its own comparison (view points: its status
text from both languages, byte for byte).

Fast pre-check (debug): fasttests' `tg.py` with `X4MP_TG_RUST=1` (or the module defines, comma-separated) builds
the debug library and links it into the -O0 test_gate.

Inside the workspace: `cargo fmt --check` and `cargo clippy --release --target x86_64-pc-windows-msvc` must be
clean. Run builds at idle priority with your own CARGO_TARGET_DIR (and zig caches) inside your worktree's `.local`.
The library is deterministic for the pinned toolchain: one built on one PC, linked on another from the same tree,
gives the same stamp-free DLL digest. So a machine without cargo can run the gate tests with a library built
elsewhere from the same commit.

GitHub runner (release workflow, windows-2022): rustup is preinstalled. The workflow needs one step before the
gate build, `rustup show` in `src/native/rust` (it installs the pinned toolchain and the MSVC target from
rust-toolchain.toml), and the module switch on the build line once a Rust module is selected by default. The digest
check (`dll_code_digest.py`) then compares a DLL with Rust in it: the Rust part is deterministic for a pinned
toolchain. Checked: the library built from a copy of the workspace in another folder, with another target folder,
links to a DLL with the same stamp-free digest as the tested one (the object paths the library records are debug
data the link drops). Name the DLL the same: its export table holds its file name.

## Adding a new module

**The crate.** `src/native/rust/<folder>/<module>/` (the folder its C twin would have, e.g.
`determinism/attention/`). In its Cargo.toml `[lints] workspace = true` and `x4 = { path = ".../x4" }`; add it to
the workspace's members, as a dependency of `gate`, and as `extern crate <module>;` in `gate/src/lib.rs`.
- `lib.rs` starts `#![no_std]` and `#![deny(unsafe_code)]`. The only `allow(unsafe_code)` files are `exports.rs`
  (the `#[unsafe(no_mangle)]` names) and `neighbours.rs` (the `unsafe extern "C" { safe fn ... }` block that
  declares the C functions it calls).
- X4 facts come from `x4::data` (generated by `tools/dev/x4_facts.py` from `src/native/engine/x4/data/*.facts`,
  the same run that writes the C header): no hex of X4's in a module. A fact the data lacks is added to the data
  (its owner: the x4 library) and generated, never typed in Rust.
- State: one `state.rs`; each static an `x4::Global<T>` (an atomic where several threads touch it), each with its
  owner thread or lock in a comment. State that C reads as one struct per concern is a `#[repr(C, align(16))]`
  struct of `x4::global::Member<T>` fields, exported under the C variable's name.
- Status rows through `x4::Row` (the twin of the C status builder: the same text as snprintf).

**The record.** The module exports one `x4::module::ModuleV1` as `x4mod_<module>`: the interface version, flags
(frame thread, before the first frame), its stop reason (the gate's finish code when `on_tick` or `owned` fails),
its needs (the X4 functions it requires, as `x4::data` facts; `x4_require` checks their pins before install), and
five entries: `install(mode)`, `on_tick(tick)`, `owned()`, `status(out, capacity)`, `restore()`. The layout is fixed
(72 bytes, asserted); a new field means a new version. Entry points beyond the five (what Lua calls) are extra
`extern "C"` functions named `x4<module>_<name>`.

**The C side.** The gate has no module registry yet, so the C unit calls the record's entries as it calls a C
module's functions; the C type `x4mod_v1` (the same 72 bytes) joins the x4 library with the first module that
needs it. Everything sits in the engine tree beside where a C module would be:
- `<folder>/<module>.h`: the exports declared (`extern const x4mod_v1 x4mod_<module>;`, the extra entries),
  included by `core/gate.c` in the module order, after the bridge's declarations. Nothing else of the module in C.
- `<folder>/lua/<module>_lua.h`: the script-facing methods, `static int lua_<name>(lua_State *L)`, each a thin
  call of an export; a status method ends with `srow_done` (tests/test_native_gate_status_rows.py), and each has
  its `METHOD(<name>)` line in gate.c's method list.
- The gate calls `on_tick` at its step (view points: the latch at the admitted step) and `owned` in its per-tick
  check (`gate_tick`, under `check_turn`); a failed check stops the session with the record's stop reason, as a C
  module's does.
- Its session switch goes in `tools/dev/native_gate_defaults.lua` (new features are on by default once proven).

**Tests.** `<folder>/tests/test_<module>.h`, included by `core/tests/test_gate.c`: the gate tests drive the module
through its C header and its record as they drive a C module (fake X4 objects from `x4/tests/`, tampered pins, the
status row). They run in both builds (rule 1). There are no `cargo test` tests: the library is no_std and abort on
panic, and what matters is its behaviour inside the C unit.

**The proof.** Gate `--test --rust` on both X4 images; the debug pre-check; a live smoke before the module is on
by default.

## What the core gives, and what a module must not do

| Need | Use | Never |
|---|---|---|
| read X4 memory | `x4::mem::read::<T>(addr)`, `Component::get(field)`, generated getters (`c.parent()`) | dereference an X4 address |
| guarded copy without the gate's policy | `x4::guard::copy` | `__try`-like tricks of your own |
| call X4 | `x4::call::function::<F>(&fact)`, `x4::call::vtable_entry` | transmute an address yourself |
| be called by X4 | an `extern "C" fn` as the target of a patched call; `x4::register_thunk!` mid-function | unwind out of it |
| patch code | `x4::patch::cas_bytes`, `alloc_near`, `make_jump_stub`; pins through `x4::mem::hash_ok` | write X4 code by any other path |
| state | `x4::Global<T>`, `x4::global::Table<T>` (16-byte aligned), atomics for Interlocked; a C state struct as `#[repr(C, align(16))]` with `x4::global::Member<T>` fields | `static mut`, locks that change timing |
| locks around X4 code | `x4::sync::Lock::with` (the C core's __try/__finally shell) | a guard that relies on Drop (no unwinding) |
| floats | `+ - * /`, `sqrt`, explicit casts; `x4::float::in_default_mxcsr` where portable_math's rule applies | `mul_add`, `powi`, libm methods, `+fma`/`target-cpu` flags |
| text | `x4::Row` | `format!` (no allocator), snprintf by hand |

Why each rule:
- **X4's memory.** X4 frees objects under us; every read is the gate's one guarded read, which also counts, honours
  the fast-read switch and shows other modules' patched code as X4's original bytes (so a pin hashed from Rust
  sees what a pin hashed from C sees). A handle is only an address; a dead one reads as None.
- **No SEH in Rust.** Rust has no `__try`. Reads go through the bridge; a Rust-only guarded copy is `x4::guard`:
  one `rep movsb` in a naked function with a fixed fault label, and a vectored handler registered LAST that moves
  RIP to the recovery label only when the fault is at that instruction (no thread state, no unwinding; every other
  handler sees the fault first, as with `__try`). Where C relies on `__finally` (a lock held while X4's code runs
  below us), the body runs inside `x4c_call_locked`, a six-line C shell.
- **No unwinding.** panic = abort; a foreign (SEH) unwind through a Rust frame restores registers only, as through
  a C frame without `__try`. Nothing in a module may depend on Drop running.
- **Globals.** C's statics are plain loads and stores under the module's thread rule; `Global<T>` compiles to the
  same `mov`, with no lock. 16-byte alignment is required: clang assumes a C global array of 16 bytes or more is
  16-aligned and clears it with `movaps` (an 8-aligned Rust array faulted in a C memset; found by the gate tests).
- **Inline assembly.** Only in the core. LLVM keeps rbx for itself, yet the `reg` operand class can still be given
  rbx: asm that swaps rbx in and out (cmpxchg16b) names every register it uses (found by the unoptimised build,
  where `in(reg)` got rbx and the swap lost the address; the optimised build had happened to pick another).
- **Floats.** rustc and zig cc give LLVM the same IEEE operations for the same source expression; the only
  differences come from what C leaves implicit (contraction, which the C build turns off with -ffp-contract=off;
  float->double promotion, explicit in Rust). Rust never contracts and has no fast-math. `test_x4_rust` proves a
  ported routine (musl's atan2) bit-identical to the C one over 2^28 inputs in two MXCSR modes.

## The boundary with the C unit

- `rust_bridge.h` exports the C gate's own implementations to Rust: `x4c_read` (read_local), `x4c_rva`/`x4c_rva900`
  (the per-build map), `x4c_hash_ok` (pins with the build table and the cache), `x4c_image`, `x4c_call_locked`,
  `x4c_unwind_capture` (the stack walk through the gate's stub pages), `x4c_row_widest`, and the gate's tick, boot
  state and frame thread. Rust never re-implements them.
- What the library owns stays the library's: patch-site objects (`x4_patch_site`), the list of installed patches
  and `x4_require` are C, and a Rust module reaches them through its C header, never with a copy of its own.
- A ported module keeps the C module's names: its state is defined in Rust under the C names (declared `extern`
  in the module's `rust.h`), its functions are `static inline` C wrappers of the Rust exports, so every caller and
  every other declaration in the unit stays as it was, the gate tests included. What the module asks of its
  neighbours (other modules' statics and functions) is a list of one-line `x4<module>_c_*` wrappers in that header.
  When the C module's interface changes (a reshape step), the port is re-matched: compile test_gate.c with both
  defines and read the errors.
- A new Rust module needs none of that: its C header declares its record and its extra entries only.

## When a C module is ported

A C module is ported to Rust when it is next **touched in substance**: a behaviour change or a new feature in it,
a bug fix that changes more than a few lines of its logic, or a reshape step that would rewrite most of its
functions anyway. Comments, renames, formatting, the generated accessors, the status builder and state structs
(the mechanical RESHAPE steps) are not substance: those stay C.

A port lands only with all of:
1. gate `--test` on both X4 images (9.00 and the hotfix) with the same PASS lines as the C module, through the
   module's unchanged C entry points, and the debug pre-check;
2. a byte-identical dump of every status row and row format of the module from both variants (as the view points'
   `tests/test_view_points_dump.c`);
3. a live smoke on the owner's save;
4. a mixed run: a client with the C module against a client with the Rust module, staying in sync (census equal)
   for the run. This is the strongest proof that the port computes the same world.
The C module stays in the tree, selectable, until the Rust one has been the default for a release.

Order of preference: pure logic and status first, then hooks and patches, float-critical code last (with a
bit-identity test like `test_x4_rust`'s).

**What stays in C or assembly for good:** the naked trampolines and stolen-byte stubs bound to one X4 site, the
`__try` shells (`x4c_call_locked` and read_local itself), the x4 library's patch objects and `x4_require`, the
unity build's glue (gate.c's includes, the Lua method list), and any module whose behaviour depends on the exact C
stack shape (stack-walk windows), unless its window is re-proven.

## The view points port

`src/native/rust/determinism/attention/view_points`, selected with `--rust-view-points` (the C module stays the
default). `core/gate.c` then includes `view_points/rust.h` in place of `view_points.h`. `rust.h` includes the C
module's `types.h` (its constants, types and state structs: one layout for both languages) and declares the state
extern; the Rust `state.rs` defines it under the C names. The module's patch sites, their pins and their writes
stay the x4 library's C (`x4/patch.h`, `x4_require`): `rust.h` includes the C module's own `sites.h`, and the
Rust side calls it through its neighbours. With `--test` the build also
compares the module's status text from both languages byte for byte (`tests/test_view_points_dump.c`).

Known differences:
- Stack windows: the Rust frames above X4's differ from the C frames (the lock's shell adds one), so the fixed
  windows (28 frames for the trigger, 62 for the UI scope) see one or two X4 frames fewer at the deep end. The
  answer only changes when the deciding X4 frame lies at that edge. Both clients of a session run the same variant,
  so this cannot part two clients of one build; it is why a mixed C/Rust run is part of the port's proof.
- A bounds error panics (the process ends) where C would read past an array; none is reachable from the latch's
  own arithmetic.
- The latch's working set past the count: C stores the stack's leftovers there, Rust zeros. Nothing reads past
  `view_count` (the status row prints the first `view_count` IDs).
