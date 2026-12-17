# Native source layout

The rules for the native engine sources (`src/native/`). They exist so that a person can open a module and read it.
The worked example is the view points module (`determinism/attention/view_points/`: the umbrella `view_points.h`
and its parts). Rules are one line each; examples are in the appendix. Tools check most of
them (the ratchet tests count violations, and the counts may only go down).

Debt: six ceilings raised 16 Dec for 0.27.0 by 02655628f (native_gate_body_pose_refs): body_pose.h /
body_pose/sites.h (and its test in tests/test_body_pose.h): to be brought back down after the release
(restructure: the two globals and the byte forms behind the x4 API layer). The counts and reasons are in
the commit that moved them in tests/native_ratchets.json.

## 1. Folders and files

- Folders by purpose, not by name prefix: `x4/` (the X4 library), `core/`, `determinism/<area>/`, `players/`,
  `presentation/`, `session/`, `diagnostics/`. The full map is `src/native/README.md`; each top folder has a README.
- About 25 files per folder at most, a module's parts folder too (join two small adjacent parts, or use two
  subfolders). Drop the `lockstep_` prefix where the folder already says it.
- A module is one file `<name>.h`. A module split into parts keeps that file as its umbrella, at the path everything
  includes, and puts its parts beside it in `<name>/<part>.h` (part names without the module's name); the umbrella
  includes them in order. (The pilot's umbrella sits inside its folder only because it moved before this rule.)
- Split a module into parts when it is over about 400 lines or mixes concerns; each part needs only the parts above it.
  A split moves no include line outside the module's folder. A module with parts keeps its types and constants
  (`#define`, `enum`, `typedef`, struct types) in the part `types.h`, which defines no variable and no function and
  is included first; a Rust port's C shell includes the same part, so both read one layout.
- Tests sit beside the module: `<folder>/tests/test_<module>.h`. Shared fakes of X4 objects live in `x4/tests/`.
- A module's script-facing functions (the `lua_<name>` methods the gate registers, with their helpers) live in
  `<folder>/lua/<module>_lua.h`; `core/gate.c` includes that file where the functions stood. A module split into
  parts keeps that file in its parts folder: `<folder>/<module>/<module>_lua.h` (`view_points/view_points_lua.h`).
- Rust modules live in `src/native/rust/` in the same purpose tree (docs/NATIVE-RUST.md); a reader finds a module by
  purpose, whatever its language.
- The gate is ONE translation unit (`core/gate.c` includes every module in order). Keep it so: it is what makes the
  digest proofs below possible.

## 2. How a module file reads, top to bottom

1. Top comment, at most about six lines: a title line (`Name: what it does`), why it exists in one sentence, when you
   would use it, how to turn it on, `Limits:` if any, `History: docs/native/history/<module>.md`.
2. `How it works` (optional, at most about six lines).
3. `Entry points`: each function other code calls, who calls it, and when in the step.
4. `Switches`: each `native_gate_*` switch with its values and default; the stop reason, by name. A default is what
   a real game gets, and three files set it: `tools/dev/native_gate_defaults.lua`, `tools/build_play_overlay.py` and
   `tools/dev/native_gate_join_overlays.py` (sessions with joinable slots). Check all three before writing "off by
   default" or listing a module as dead weight.
5. `Parts` (a module folder's umbrella only): each part file with one line.
6. State: one named struct per concern, each field with a short comment saying what it is and who writes it.
7. The implementation in titled sections (`/* ---- Title ---- */`), ordered so each needs only what is above it.

Definitions may be moved freely inside a module: the compiler emits internal functions and data in order of first
use, so reordering does not change the DLL (checked by the digest).

## 3. Comments

- One idea per sentence. No parenthesis inside a parenthesis. No chains of colons and semicolons.
- Plain words first; a term of art only where a reader needs it to search the code.
- Addresses, offsets, registers and row formats are not prose: they are named constants and field lists in code (or in
  `x4/`), each with a few words at most.
- Why a thing exists is one sentence. The story of the bug that led to it (dates, run names, places, distances) goes
  to `docs/native/history/<module>.md`, never into the source. History says what was found and why the code is so; it
  never quotes people or names machines, saves, report codes, user names or servers.
- Caveats are a short `Limits:` list.
- Comments inside functions say why, not what the next line does; one line where possible.
- Lists in comments are aligned with two or more spaces after the star; label lines start with `Status:`, `Limits:`,
  `Turn on:`, `History:`.

## 4. Code

- `clang-format` with `src/native/.clang-format` (pinned version, `tools/dev/native_format.py`): 110 columns, one
  statement per line, braces always, includes never sorted, string literals never broken.
- A `#define` stays on one line: put a long comment above it, not behind it (tools read macros line by line).
- Generated files are never formatted, split or edited by hand (the list is `src/native/.clang-format-ignore`):
  change the generator or its data and run it again.
- `// clang-format off: tools/dev/x4_build_table.py ...` regions stay exactly as they are: the build table finds a
  byte literal's address by its line.
- File-level names are full words with the module's name as prefix (`view_points_...`); no new two- to four-letter
  prefixes. Units in names (`_ms`, `_ticks`, `_bytes`). Enums for modes, not ints. `const` where it holds.
- A name containing `STOP` is a stop reason (the registry test reads `#define *STOP* <n>`).
- Small functions with one job; long ones are split when they are next touched (a ratchet counts them).
- No unexplained literal: a number is a named constant with a one-line reason, or it goes away.
- Locks: acquire and release on their own lines around a block that holds only the guarded work.

## 5. X4 access: only through `x4/`

- The library is `src/native/engine/x4/` (included as `x4/x4.h`). Every X4 fact (function address, global, field
  offset, vtable slot, patch site with its original bytes, size, fingerprint) is DATA in `x4/data/`, one file per X4
  area. `tools/dev/x4_facts.py` generates the C headers (`x4/generated/`) and the Rust bindings from it and checks
  them (`--check`); sizes and fingerprints are filled from the pinned 9.00 image, never typed. Later builds map
  through the generated build table, as today.
- The TARGET: X4 objects are value handles, one type per class (`typedef struct { uintptr_t raw; } x4_zone;`),
  passed and returned by value, and no module holds a raw pointer into X4. A module gets there in two passes:
  after pass (a) it is "numbers named, pointers still raw"; pass (b) turns its variables, fields and parameters into
  value handles, module by module.
- Pass (a) keeps the machine code; proof = identical digest. It does only this: every X4 number becomes a named fact;
  reads go through the order-keeping read macros on the existing pointer variables; X4 calls go through wrappers of
  the old shape. No statement moves (moving even a store before or after a read reorders the code; measured). No
  variable, field or parameter changes its type.
- Pass (b) is everything that changes the machine code; proof = gate tests on both images. It is: value handles as
  the types of variables, fields and parameters; value getters; needs lists with `x4_require`; patch-site objects;
  state structs (steps 2b, 3 and 4 of section 9b). Handle-typed locals, fields and parameters changed the code in
  measured cases (a stack frame laid out differently where the function was inlined; a compare with its operands
  swapped), so they belong here and not in (a).
- The two read forms:
  - read into, on a raw pointer (pass (a)): `x4_<class>_read_<field>_at(pointer, &out, size)`; on a handle (pass (b)):
    `x4_<class>_read_<field>(h, &out)`, true when read: `if (!x4_component_read_parent(c, &c)) return;`. Both are
    function-like macros that expand to the `read_local` call with its arguments in the original order (a static
    inline function evaluates the address after its other arguments and reorders the code; measured); the handle
    form adds a class check that emits no code;
  - value getters (pass (b)): a handle getter returns the handle, null when there is none or it cannot be read
    (`x4_component_parent(c)`, test with `x4_is_null(h)`); a scalar getter returns a result struct
    (`x4_i32 level = x4_component_attention(c); if (!level.ok) ...`).
- X4's own functions are called through library wrappers: `x4_component_set_attention(c, level)`.
- A module names the X4 functions it depends on in a needs list, an array of pointers to the library's
  `x4_function` facts, and checks them with one call: `x4_require(view_points_needs, count)`. No tables of address,
  size and hash in modules, and no table indexed by a fact number (it would put every later fact into the DLL).
- Modules not converted yet hand raw pointers over through the bridge (`x4_component_from_pointer`,
  `x4_component_pointer`, in `x4/core.h`); each use is counted and goes away when the other side is converted.
- Patches are `x4_patch_site` objects aimed from the facts: install, state, restore, owned (section 5b). The library
  keeps every installed site in one registry, so other modules' fingerprints read X4's original bytes.
- Outside `x4/` these are forbidden: raw X4 hex, casts to or from pointer types, pointer arithmetic, `read_local` and
  friends, `void *` for X4 things, casts of X4 addresses to function pointers.
- Allowed C pointers in modules: our own buffers and strings (`char *out, size_t capacity`), arrays of our own records
  and pointers into them, builder arguments (`&row`), and our own callbacks.

## 5b. Patch sites (the design step 3 converts to; library `x4/patch.h`, owner x4gen)

Today about 190 modules write X4's code, each with its own install, check and restore. Step 3 moves them onto one
type. Each place we write is an `x4_patch_site`; its X4 side is an `x4_site` fact.

- The fact `x4_site` (generated, const): the 9.00 RVA, X4's bytes (or the X4 target its displacement names), the
  pinned function that holds it, its kind, a load's ModRM. Kinds, numbered once and only appended to: `other`,
  `load`, `call`, `call_through`, `jump`, `entry` (a function's first word), `slot` (a vtable or data pointer),
  `data`, `branch` (a jcc flipped or cut). `x4_facts.py --image` checks each against the 9.00 image. A list of
  sites is a generated array of `x4_site`; a module builds its array of objects from it.
- The object (a module's static; one per place written; hand-written in `x4/patch.h`, never generated; the layout
  every language uses):

```c
typedef struct x4_patch_site {
    const x4_site *site;         /* the fact */
    const char *owner;           /* the module's name: registry, logs, the overlap refusal */
    unsigned char *base;         /* the image written; NULL: X4's (tests: their copy) */
    uint32_t at;                 /* the first byte compared, a 9.00 RVA */
    uint8_t length;              /* bytes compared, 1..16 */
    uint8_t skip;                /* leading bytes compared, never written (a load's opcode and ModRM) */
    uint8_t write;               /* x4_patch_write: how they go in */
    uint8_t memory;              /* X4_MEMORY_CODE (flushed; hidden from fingerprints) or X4_MEMORY_DATA */
    uint8_t aimed;               /* ours is built (aimed at a target) */
    uint8_t installed;           /* ours went in and were not taken back */
    unsigned char original[16];  /* X4's bytes in the running build */
    unsigned char ours[16];      /* our bytes now */
    struct x4_patch_site *next;  /* the registry of installed sites */
} x4_patch_site;
```

- Aim, one call per kind, builds `original` and `ours` and writes nothing: `x4_patch_aim_load(p, fact, slot)` (the
  d32 reads our pointer slot), `_call` and `_jump(p, fact, code)` (rel32), `_call_through(p, fact, slot)` (a 6-byte
  call becomes `call [rip+d32]`), `_entry(p, fact, code, prefix)` (`e9 rel32`, nops to the prefix, the rest of the
  word kept), `_slot(p, fact, function)` (8 bytes), `_bytes(p, fact, ours, length)` (jcc flips, nop-outs,
  immediates, data words). X4's bytes come from the fact, from X4's target through the build map, or from
  `X4EXPECT` for the running build; live memory is read only inside a span the module pinned first.
- Write (`x4_patch_write`), chosen per site; a conversion keeps the module's current way:
  - `X4_WRITE_BLOCKS` (default): compare-and-swap of each aligned 16-byte block (`x4_code_compare_and_swap`);
  - `X4_WRITE_ONE_BLOCK`: the same, refused when the bytes cross a block (today's `pview_cas`);
  - `X4_WRITE_WORD`: one interlocked compare-exchange of 2, 4 or 8 bytes (entry words, vtable slots, data words);
  - `X4_WRITE_FROZEN`: other threads suspended, none inside the bytes, then the blocks (today's `pmath_freeze`);
  - `X4_WRITE_SELF_JUMP`: a jump to itself first, then the far block, then the near one (`nmesh_split_cas`);
  - `X4_WRITE_QUIET`: a plain write; the caller guarantees nothing runs there (before the first tick, a parked
    MoveWorker, the join save).
  Every protection change goes through `code_protect` (`x4/code_protect.h`). Code is flushed; data is not.
- Lifecycle; each call answers 1 on success:
  - `x4_patch_install(p)`: only when the bytes are X4's and no installed site overlaps them; then it joins the
    registry;
  - `x4_patch_state(p)`: `X4_PATCH_X4` (0), `X4_PATCH_OURS` (1) or `X4_PATCH_FOREIGN` (-1). It reads raw memory,
    never through the fingerprint view (that view shows X4's bytes);
  - `x4_patch_owned(p)`: installed and the bytes are ours;
  - `x4_patch_restore(p)`: ours become X4's and the site leaves the registry; X4's already: it leaves; foreign:
    nothing is written, it stays installed, the answer is 0 (the module stops as today);
  - `x4_patch_rewrite(p, ours)`: an installed site from its current bytes to new ones (the gate's dt word, SETA's
    speed word, a page aimed anew);
  - sets, `x4_patch_set` {sites, count, policy}: `X4_SET_ALL_OR_NONE` takes back what went in when one fails;
    `X4_SET_IN_ORDER` stops at the first failure and keeps the rest for restore. Install, owned and restore work
    on a set; `x4_patch_set_owned_slice(set, first, count)` checks part of a large set per tick.
- The registry is the one answer to "X4's code as shipped": `x4_patch_read_original(base, rva, size, copy)` (used
  by `x4_require` and every pin; `x4_require` skips a function with no pin, size 0), and the gate's view for
  `hash_ok`, `read_local` and `sample_read`
  (`fp_patch_view` in `core/gate.c`) reads it too, for code sites only. A module's `_overlaps` and `_unpatch_copy`
  pair, and its own pin over a "normalised" copy, go away when it converts.
- Shared resources are library calls, never module copies: `x4_near_page(anchor_rva, size, protect, fits)` (the one
  search within reach of rel32), the shared stub page, the gate's thunk slots (`thunk_slot_ready`), unwind entries
  (`unwind_stub_add`). Pages, stubs and thunks are never freed: a thread may still be running them.
- The per-tick check: `x4_patch_owned` is a raw read of at most 16 bytes and a compare. The gate's checks cost about
  0.6 ms per tick on 9.00 today, mostly pin hashes (kept by `hash_kept`). A conversion keeps each module's cadence,
  turn and stop reason; the large sets (exact reciprocal windows, solver init sites) check a slice per tick.
- Not patch sites: heap objects and per-object vtable copies, the coverage census's self-removing int3 marks, the
  Linux port (frozen). They keep their own code.
- Step 3 for a module: one aim function builds its sites from the facts; its `_done` flags become `installed`; its
  byte builders, state functions and install and restore loops become library calls; its pin table becomes a needs
  list and `x4_require`; its `_overlaps` pair leaves `fp_patch_view`. Stop reasons and status keys stay.
- Order: x4gen's generated facts, the pilot's step 3, then `x4/patch.h` on this layout with view points moved onto
  it (readable2, reviewed by x4gen); then the folders follow. The library implements a write way, kind or
  resource when the first module that needs it converts; until then `x4_patch_install` refuses it.

## 6. State, switches, status rows

- A module's state is one named file-level struct per concern, used directly (no pointer passing). Each field says
  what it is and who writes it (thread or lock).
- Stop reasons are named constants registered in `docs/LOCKSTEP-REGISTRY.txt`; switches are declared once in
  `tools/dev/native_gate_defaults.lua` (value, prerequisites, one-line reason) and listed in the module's `Switches`.
- Status rows are built with the status builder (`diagnostics/status_builder.h`; statusb converts them), one
  field per line:
  `status_row row = status_begin(out, capacity); status_u64(&row, "calls", ...); return status_end(&row);`.
  The text stays byte-identical: tools and tests parse the keys.
- Diagnostics (watches, traces, rows for one investigation) live in `diagnostics/` or in a module's `rows` part, so a
  reader of the feature sees the feature.
- Product code found inside a diagnostic moves to the product's folder as whole definitions, in a file of its own
  or into the product module it serves. The diagnostic includes that file at its top, so `core/gate.c` and the order
  of definitions stay. The only tokens added are prototypes. Text only, digest identical (example: 9c09f0f34).

## 7. Tests

- One test file per module, beside it; test functions named for the behaviour they check.
- A synthetic test is no evidence of behaviour in the real game; say which kind ran.
- Python tests that read C sources use `tests/native_text.py` (owner fmt): `code`, `has`, `function`, and
  `module(path)` for a module with its parts in place. Never match raw lines, comments or layout; no test keeps a
  comment alive.

## 8. Proofs: nothing lands without one

| Change | Proof |
|---|---|
| comments, whitespace, line breaks, braces, order of definitions, splitting into parts, file moves, formatter | stamp-free digest of the gate DLL identical (`tools/dev/dll_code_digest.py --full`) and `tools/dev/native_scan_check.py` shows the tools find the same facts |
| pass (a): named facts for the same numbers, order-keeping read macros on the existing pointers, wrappers that keep the old call shape, no statement moved | digest identical (measured); where it is not, find the construct and rework the commit |
| pass (b): value handles as types, value getters (result structs, null-on-failure handles), control flow rewritten or split, status builder, `x4_require`, patch-site objects, state structs, renames that move data | gate `--test` on both X4 images with the base's PASS count, the fast pre-check, and for status rows a byte-identical before/after dump |

Builds at idle priority, with your own `ZIG_GLOBAL_CACHE_DIR` and `ZIG_LOCAL_CACHE_DIR`; test programs at below-normal
priority (at idle, under load, timed asserts fail at random). Never launch X4 for a reshape.

## 9. Tools that read the sources as text

Keep these working; `native_scan_check.py` compares what they find before and after.
- `tools/dev/x4_build_table.py`: a pin is a 64-hex string with its RVA and size within a few lines (best one line:
  `{rva,size,"sha"}`); a byte literal takes its address from a number or macro name within 3 lines above it.
- `tools/dev/lockstep_linux_map.py`: `X4P(EXPR)`, `hash_ok(image+...)`, `{rva,size,"sha"}` rows, `#define NAME value`.
- `tests/test_native_gate_status_rows.py`: `static int lua_<name>(lua_State *L) {` bodies end with `srow_done`.
- `tests/test_lockstep_registry.py`: `#define <...STOP...> <n>` is a stop reason.
- Log analysers parse status rows by key: never change a key or the order of keys in a row.

## 9b. How to convert a module, step by step

Each step is its own commit, handed over with its proof. The view points pilot did each one; read its commit.

1. **Text** (pilot 62f980d9b). Write the top comment, entry points, switches and parts list; move the bug stories to
   `docs/native/history/<module>.md`; title the sections; split a big module into parts (definitions may move); run
   the formatter. Never touch a token except braces and redundant prototypes.
   Proof: digest identical; `native_scan_check.py --old ... --new ...` equal; a comment-blind token compare shows
   only braces. (`native_format.py --verify` compares comments too, so it proves only commits that change none.)
   Tools for the job: clang-format (`.clang-format`), a comment wrapper that never joins list lines.
2. **Pass (a): X4 numbers named.** Every X4 address, offset and vtable slot becomes an `x4/` fact; every read goes
   through the order-keeping read macro on the pointer variable the code already has; X4 calls through wrappers of
   the old shape. Variables keep their types; no statement moves; no value getters. Afterwards the module is
   "numbers named, pointers still raw". Who: x4gen runs `tools/dev/native_x4_convert.py` over a whole top folder
   (one commit per top folder) once its facts and that folder's step 1 are on the line, and lists what the tool
   left in `RESHAPE/inventory/pass-a-left/<folder>.tsv`; folder agents never run the converter and do that list by
   hand afterwards, on the coordinator's word.
   Proof: digest identical and `native_scan_check.py --tree` equal. A pass-(a) commit whose digest moves is wrong:
   find the construct that moved it and rework the commit; it is never "proven by gate tests instead".
   Worked examples: the modules x4gen converted with that tool (board). The view points pilot's 1ed19c458 is NOT a
   pass-(a) example: it did (a) and (b) at once, which is why its digest moved.
2b. **Pass (b): value handles, then reading better**, in separate commits (view points 1ed19c458 is the example):
   variables, fields and parameters become value handles (no raw X4 pointer left in the module); then value
   getters and small functions instead of long ones. Tests move along (the compiler finds every site: a handle does
   not convert to a pointer). Proof: gate tests on both images with the base's PASS count. Behaviour never changes,
   not even where no reader looks (view points 78612c2e4 took one back).
3. **Needs and patch sites** (pilot: the next commit). The module's fingerprint table and loop become a needs list
   and `x4_require`; its own compare-and-swap, state, install and restore code become `x4_patch_site` objects
   (section 5b). Starts when `x4/patch.h` has the 5b layout (the board says so).
   Proof: gate tests on both images.
4. **State** (pilot: view points' step 4). Loose globals become one struct per concern with each field's writer
   noted. The step touches only the module's folder: state that other modules read stays a global with the
   module's prefix, listed under `Shared:` in the module's state block with its readers, and joins its struct in a
   later commit that changes every reader. Folder agents never edit the body of a status function (the comment
   above it is fine): statusb alone moves status rows onto the builder, one commit per subfolder after that
   folder's step 1 has landed, with a byte-identical status dump before and after.
   Proof: gate tests on both images.

Stop a step and say so when its proof fails; never weaken a proof to land a commit. A module whose logic needs a
rewrite rather than a reshape goes on the list of Rust port candidates instead.

## Appendix: examples

A top comment (the body watch):

```c
/* Body watch (diagnostic, off by default).
 * Logs every write to one physics body's position between two ticks: the thread, the code that wrote it,
 * and the new position. Use it when one body ends up in different places on two PCs.
 * Turn on: native_gate_body_watch = {saved ID, record, first tick, last tick}; needs native_gate_physics_trace.
 * Limits: threads started after arming are not watched; it takes two of the CPU's four write watches.
 * History: docs/native/history/body_watch.md */
```

A function before and after pass (b) (value handles and value getters, one statement per line):

```c
/* before */
static void *view_class_of(void *object,int klass) {
    unsigned char *p=object;
    for(unsigned depth=0;p && depth<16;depth++) {
        void **vtable=NULL;if(!read_local(p,&vtable,8) || !vtable) return NULL;
        int (*is_a)(void *,int)=NULL;if(!read_local((unsigned char*)vtable+0x11e8,&is_a,8) || !is_a) return NULL;
        if(is_a(p,klass)) return p;
        if(!read_local(p+0x70,&p,8)) return NULL;
    }
    return NULL;
}

/* after: the component itself or its nearest ancestor of class `wanted`; null when there is none */
static x4_component view_points_ancestor_of_class(x4_component component, x4_class wanted) {
    for (unsigned depth = 0; !x4_is_null(component) && depth < VIEW_POINTS_CLASS_SEARCH_DEPTH; depth++) {
        x4_bool matches = x4_component_is_class(component, wanted);
        if (!matches.ok) {
            return x4_null_component();
        }
        if (matches.value) {
            return component;
        }
        component = x4_component_parent(component);
    }
    return x4_null_component();
}
```

A module's needs instead of a fingerprint table:

```c
/* before */
static const struct {unsigned rva,size;const char *sha;} view_funcs[VIEW_FUNCS]={
    {0x753350u,0x127u,"a95dac8c3bf705530eb7892fac20ee67ed612d1d5e0fc5bb60f9eb84864a82d5"}, ... 12 rows ...};

/* after */
static const x4_function *const view_points_needs[] = {
        &x4_fn_positional_compute_attention,
        &x4_fn_object_compute_attention,
        ...
        &x4_fn_component_set_attention,
};
```
