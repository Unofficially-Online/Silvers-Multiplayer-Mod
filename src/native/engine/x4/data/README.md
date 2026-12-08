# X4 facts

Every number the gate knows about X4.exe, by X4 class: the one source of the generated C header
(`../generated/facts.h`) and the Rust bindings (`src/native/rust/x4/src/generated.rs`).
`python tools/dev/x4_facts.py` writes both; `--check` fails when they are stale; `--image <9.00 X4.exe>` also
fills `derived.tsv` (pin sizes and SHA-256, each fact's address in the later builds) and checks every value.

A file holds the sections of one area of X4. A section starts with `class` (an X4 class: it gets a value handle)
or `area` (globals, free functions and constants with no object); a section of the same name in a later file
continues it. `inventory/` holds the facts the reshape's folder inventories named (written by
`tools/dev/native_x4_names.py --write-data`, then marked by `tools/dev/x4_verify.py --write`). Every inventory fact
carries one of three standings: `status=verified` (a check of X4 confirmed it: the atlas's accesses, vtables or
names, the image, a name audit's RIGHT, or a person's settled name with evidence), `status=evidenced` (a hand part's
evidence row names it and the name audit sampled and passed that hand part; its comment says evidenced) or
`status=proposed` (only proposed by the folders; its comment says unverified). Modules name verified and evidenced
facts; a proposed fact rises with evidence, never by being used. A site the inventory gave no kind carries the kind
and target its bytes decode to. The hand-written files' facts (here, and evidence.facts with the evidence of each)
are a person's and carry no status. Then one fact per line:

    kind  name  value  key=value ...  -- one-line description

| kind | value | keys | C | Rust |
|---|---|---|---|---|
| `class` | | `base=` `id=` (is_class id) | `x4_<class>` handle, `X4_CLASS_<CLASS>` | `Class` handle, `<class>::CLASS_ID` |
| `field` | offset | `type=` u8 i8 u16 i16 u32 i32 u64 i64 f32 f64 bool address vtable or a class; `getter=no` | `X4_OFF_<C>_<N>`, `x4_<c>_read_<n>(h, out)`, `x4_<c>_<n>(h)` | `<c>::N: Field<T>`, `Class::n()` |
| `slot` | vtable index | | `X4_SLOT_<C>_<N>` | `<c>::slot::N` |
| `function` | 9.00 RVA | `pin=` partial length, `end=` | `X4_RVA_<C>_<N>`, `x4_fn_<c>_<n>` | `<c>::function::N` |
| `pin` | 9.00 RVA | `len=`, `in=` | `X4_RVA_<C>_<N>`, `x4_pin_<c>_<n>` | `<c>::pin::N` |
| `site` | 9.00 RVA | `in=` `bytes=` `kind=` (load call call_through other) `modrm=` `target=` | `X4_RVA_<C>_<N>`, `x4_site_<c>_<n>` | `<c>::site::N` |
| `sites` | | the `site` keys for every row | `x4_<c>_<n>[X4_<C>_<N>]` of `x4_site` | `<c>::site::N: [Site; n]` |
| `global` | 9.00 RVA | | `X4_RVA_<C>_<N>` | `<c>::global::N` |
| `rva` | 9.00 RVA | | `X4_RVA_<C>_<N>` | `<c>::rva::N` |
| `const` | number | `type=int` (default unsigned) | `X4_<C>_<N>` | `<c>::N` |
| `table` | | `type=` `fields=name:kind,...` | `x4_<c>_<n>[X4_<C>_<N>]` | `<c>::N` |

Rows of a table or a site list follow it, indented, one per line. `in=` and `target=` name a fact (`name` in the
section, or `section.name`). Names are lower_snake_case and unique within their section. All addresses are X4 9.00
RVAs; `lockstep_builds.h` maps them to the running build.

Accessors: `x4_<c>_read_<n>(h, out)` compiles to the raw `read_local(object + offset, out, size)` it replaces (a
conversion keeps the digest); the value getters `x4_<c>_<n>(h)` (result structs, none on failure) change the code at
the call site, so a module takes them in a gate-tested commit.
