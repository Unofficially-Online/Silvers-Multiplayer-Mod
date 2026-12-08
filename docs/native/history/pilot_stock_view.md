# Pilot stock view: history

What was found, and why the code is the way it is. The module: `src/native/engine/players/input/pilot_stock_view.h`,
a piece of stock piloting (`players/input/pilot_stock.h` includes it). Newest last.

## 29 Oct: slot 1's view in the record (record v3)

Simulation code reads the local camera's mode in four places that decide how the player's ship flies and fights
(build 9.00; the camera is `*(Universe+0x3d0)`, `+0x868` its mode, 0 = cockpit):

| Reader | 9.00 RVA | What the camera decides |
|---|---|---|
| PlayerController coefficients | 0xd924d0 | in cockpit mode the twelve rotation coefficients are scaled by the camera's FOV factor `0x97c140` (block `0xd93052..0xd93087`, the SIM region "coefficients") |
| Engine (secondary vtable slot 5) | 0x54ee80 | the player's ship's engines get the macro's cockpit factor (`+0xb70`) only in cockpit mode (`0x54efb5..0x54efd6`) |
| Ship::vfunc836 (XShapeFilter, query layer `0x395cd5c`) | 0x7d4d40 | the player camera's ship is excluded only in cockpit mode (`0x7d4d7a`: an external camera returns false at once) |
| "floating view" (an external camera not on the player's object) | 0x9fbf50 | Weapon::vfunc1041 `0x81bb50` and MissileLauncher::vfunc1041 `0x6093e0` (Weapon::Move `0x81476c`: manual control of the player's guns) are off while it is true (calls `0x81bba3`, `0x609440`) |

The record carries slot 1's view (cockpit bit, floating bit, FOV factor), and every client answers these four reads
from the replayed view of the tick (neutral before the first replayed record: cockpit, not floating, factor 1).

How the reads are redirected. The three blocks start with a five-byte jump to a trampoline on a page near the image
(one 16-byte CAS each, inside one aligned block; the tail of the replaced first instruction and the rest of the block
are left as they were); the two calls are re-pointed. The trampolines call the stubs with the stock register and stack
state and jump back to the block's own continuations:
- coefficients (`0xd93052`): `mov rax, stub; call rax` leaves the factor in xmm0; `mulss xmm11, xmm0` and
  `mulss xmm9, xmm0` scale the two registers the block scaled; then back to `0xd93087`.
- engine (`0x54efb5`): the stub answers cockpit; `test al, al; je` picks the second of two absolute jumps: cockpit goes
  on to the multiplication at `0x54efd6`, otherwise to `0x54efdf` past it.
- ship filter (`0x7d4d7a`): rax holds the Universe at the site, so the trampoline keeps it in rbx around the call and
  puts it back; an external camera takes the first jump (`0x7d4eb5`, return false), cockpit the second (`0x7d4d93`).
- the two floating-view calls: the trampoline only jumps to the stub, which returns to the caller.

The page is searched outward from the first site in 64 KB steps until every site reaches it with a rel32 (with 64 KB
to spare). The jump sites' trampolines run their stub in the patched function's own frame (rsp as at the site), so
they get unwind entries (`x4/unwind.h`); the call sites' trampolines only jump and need none. Every pass rebuilds each
trampoline in a buffer and compares it and each site byte for byte; a difference fails the window
("stock_view_lost"). The restore runs last site first and leaves a site alone that already holds X4's bytes.

The record also carries slot 1's soft target (player `+0x6dd0`, as a portable ID; 1 when it has none) for readers that
need it per slot (the camera agent, MD player.target). Applying it is the UI replay's
(`presentation/ui/replay/ui_replay.h`: `0x9fcd70` is a getter, the writer `0xaecb60` is UI code). Presentation readers
of the same camera fields (`0x6da210` cockpit effects, HUD, UI) keep the local camera.

Calls are counted per phase: the frame thread simulating (MoveWorker, the tree at `0xd95180`), the main thread, other
threads (physics and pathing jobs), the frame thread rendering (VBI slot 10). Live, nothing ran on the main or other
threads; X4 renders on the frame thread. The first three must be equal on every client; only rendering follows the
camera.

## 29-30 Oct: every slot

With stock piloting of slots 2..N each slot's record carries its view, and a reader inside slot k's scope on the frame
thread sees slot k's view; outside any scope, slot 1's.

On a client whose own slot's player is not X4's own (client k seated as its slot's player), the sample reads the soft
target from that player (`pview_slot_player`, set by pilot_slots). When the UI replay's target family is off, it takes
the target this client selected for its slot instead (`pview_slot_target`, kept by pilot_present and cleared by
pilot_death).

## Per-slot view inputs for the camera agent

`vpl_slot_count`, `vpl_soft_target` and `vpl_external_view` give the camera agent (`native_gate_xs_camera`,
`determinism/attention/region_camera.h`) each slot's view. Slots 1..`vpl_slot_count()` are the pilot slots of a stock
session with the view installed; every stock slot has its record (a slot without one answers "no soft target,
cockpit"). The values are this tick's replayed records, identical on every client (neutral before the first record).
The soft target is a portable ID (`determinism/creation/world_identity.h`: compare it with `world_identity_portable`
of a ship's runtime ID); 1 is a target without one, 0 none.

## Patch helpers used elsewhere

`pview_cas` (a 16-byte compare-and-swap of up to 16 bytes inside one aligned block), `pview_abs_jump`
(`jmp [rip+0]` with an 8-byte target) and `pview_mov_rax` (`mov rax, imm64`) were written for this module and are
used by many other modules since. They belong in the `x4/` patch and thunk builder.

## Default

The module has no switch of its own: it is installed with stock piloting (`native_gate_pilot_stock`), which is a
session default. An old top comment still called it "default off" after stock piloting became the default.
