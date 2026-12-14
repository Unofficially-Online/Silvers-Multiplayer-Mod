# Build RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/build_rng.h`. Newest last.

## 29 Oct: build storages updated at other ticks

With the event listeners' draws keyed (native_gate_event_rng = 'key'), every keyed delivery agreed on both clients
except U::UpdateBuildEvent (vtable `0x2ac1710`, type 0x20d) on U::BuildStorage sources (`0x2aaca18`): 1432 of 1436
deliveries carried other due times per client, all inside [67.083, 77.083) s, the snapshot's load time 7.083 + 60 +
[0, 10). The scheduler `0x428800` (BuildStorage, time) posts at the given time, or for time <= 0 at now + 60 +
Random::FloatRange(TLS+0x318, 10.0) (the call at `0x42892e`). The snapshot load reschedules nearly every build
storage that way on the loading thread, whose word differs per client. From tick 3600 on the build storages updated
at other ticks on each client (construction resources and their trade offers), and the listeners' draws then shifted
the frame word.

## The fix

The call at `0x42892e` goes through a trampoline on a private page (`mov r8, rdi`: the build storage, held in rdi
from `0x428816`; then `jmp`) to the keyed draw: it runs on a private state seeded from the storage's portable key
and the thread's game time (TLS `+0x300`) instead of the thread's word, which is left untouched, during the load as in
admitted frames (both clients load the same save at the same game time). A storage without a portable key draws from
its class vtable and the game time: the same for every such storage of that class at that time (counted as
fallback). One whose vtable is not in the image draws natively (counted as unmapped).

Pins: the scheduler `0x428800..0x428970` with our displacement read as the original, and Random::FloatRange
`0x14ddc90`. The displacement is written by compare-and-swap at arm (before the snapshot load), re-checked every gate
tick (stop 152), restored at the stop. It shipped off by default and is now a session default.
