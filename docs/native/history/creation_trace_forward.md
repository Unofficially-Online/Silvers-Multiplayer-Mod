# Creation trace wrappers: history

How the forwarding wrappers came to carry the ship-loadout key. The module:
`src/native/engine/determinism/random/creation_trace_forward.h` (before the move `lockstep_creation_trace_forward.h`, then `diagnostics/traces/`). The trace:
`docs/native/history/creation_trace.md`; the hooked calls: `docs/native/history/creation_trace_contract.md`.

## Original once (27-28 Oct 2026)

The wrappers were written for the construction observer. X4's original runs exactly once. The diagnostics keep each
argument's width, out-references and the integer or XMM result. A native query is never replaced by a second call for
observation. The thread's last-error value is saved around our Win32 reads, because X4's code may read it after the
call. A fault in the original aborts the record in a `__finally` and keeps unwinding; the record is marked
incomplete, never closed with an invented zero. A test executable runs every wrapper over synthetic originals:
nine ABIs, the original called once, and 36 cases of a foreign exception that keep its payload and unwind once.

## The ship-loadout key (29 Oct 2026)

A long test found about 20 ships made by the save's load with the same macros on both clients but different equipment
(366 against 367 created IDs at tick 0; the differing IDs were exactly the differing equipment). They were job ships:
the job spawn `0xf06650` (`U::JobSpawnSource`) calls `ShipGenerator::Generate 0xc841b0` with the job's own generator
state (job `+0x528`; JobDB seeds it from FNV-1a of the job ID xor the session seed at `0xef8fe7`; the save keeps only
job IDs and flags) as its seventh argument, as do god spawns and create_ship (its seed attribute). Generate passes the
state to the macro choice and to InitializeShip `0xc82060`, but the loadout generator `0x50e4a0` draws from the calling
thread's TLS word (TLS slot 0 `+0x318`), which during the load is the per-thread time-seeded word.

`native_gate_spawn_rng` keys those draws by the caller's explicit generator state. It takes the same Generate entry
and thunk slot 3072 as the creation trace, so Generate's wrapper opens the spawn RNG scope around the call. The two
owners exclude each other: the trace refuses while the spawn RNG is installed, and the other way round.

## The call site and the chain (5 Nov 2026)

The spawn RNG rows got the Generate call site (its return RVA: the job spawn `0xf0673a`, the god `0xba1b8b`,
create_ship `0x5e672a`), then the first four image frames above it, to tell the job spawn's callers apart
(RequestJobShipAction `0xbc1220`, CreateReplacementSubordinatesAction `0xbc3410`, the job engine `0xf0bff0`).

## Stack walks through the stubs (27 Nov 2026)

The chain is taken with the gate's own unwinder, which walks past every stub page; each stub that calls has its frame.
