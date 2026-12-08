# Creation RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/creation_rng.h`
with `creation_rng_contract.h` and `creation_attach.h`. Newest last.

## 28 Oct: command-bound construction RNG scopes

An opt-in experiment on the two-player construction fixture (protocol 2): one XL builder ship built by command at a
reserved tick. Two scopes borrow the building thread's validated TLS RNG word: constructor A (the ship generation,
called from CreateShipAction::Execute, the call returning to `0xba1b8b`) and the lazy Navigation B (the call returning
to `0xea4b5e`, for the same object, whose prior static movement controller is checked by vtable). Each scope writes a
key derived from the manifest (epoch, handle, reserved tick, sequence, world seed, macro, owner, snapshot, plan) and
restores the caller's word afterwards. No native identity is enrolled. Unrelated creation calls outside the selected
object's lifetime are left untouched.

The TLS word is only written after the memory region holding it was checked committed and writable, twice, with the
game time and view byte of the TLS block unchanged. Only our aligned write is guarded: a fault does not escape while
creation_lock is held, and no exception raised by X4's own call is intercepted. The owning wrapper's restore
obligation is published before the first write. On unwind only resident records are read, never a borrowed outref,
object or context.

The composition is closed: exactly the writers already exercised (boot options `0x84fffffffffff`, every seeded
module on, every world trace and player writer off). There is no reduction of the mask at run time; the optional
writers configured from Lua do not all live in the boot options, so each is checked by name.

The pins reuse the creation trace's patch contracts: under the lock, only the exact patch bytes still owned are
put back in a private copy, then the full original bodies are checked again, callers and initializers included.

The manifest contract (`creation_rng_contract.h`) holds the closed fixture manifest and the key arithmetic only: no
memory write, hook, player authority or X4 call, so the stand-alone creation tests include it. Its legacy helper
`creation_rng_preimage` keeps the exact mode-1 contract for old callers and tests.

## 28 Oct: acknowledgements and reattachment

The UI acknowledges the configuration (ACK1) before boot. After the load the UI reattaches (ACK2) and must present the
identity prepared before it (creation_attach). The prepared identity is not a successful attachment of the registry
or the RNG, and it never changes seed material, X4 objects or observer cursors; its `valid` flag is published last,
once, under creation_lock. The boot identity is local: never a seed or a value peers compare; the system RNG nonce
does not draw from the game's RNG. An acknowledgement cannot reset scope admission. ACK2 progress is refused when it
would go backwards, and Load evidence in an impossible order is refused. Phase 3 can stay unchanged while the main
thread admits its first frame, so ACK2 takes a fresh atomic look at the issued tick at commit rather than reuse the
early load's.

## 29 Oct

The gate went to N clients (input wire 3); these fixtures stay on protocol 2 with two players.

## 2 Dec

Moved onto the build table (X4P) for the X4 hotfix of 2 Dec.
