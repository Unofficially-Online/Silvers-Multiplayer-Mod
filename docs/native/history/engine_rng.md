# Engine RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/engine_rng.h`.
Newest last.

## 29 Oct: a travel flag taken at another tick

A ship's flight model does not read its engines continuously: the flight parameter slots of its pathing agent
(agent + i*0x1a0: `+0x24` max speed, `+0x191` boost, `+0x192` travel = the engine's `+0x340`, `+0x198` travel speed)
are refreshed by `0xea1e80`. NavigationController::OnUpdateEngineParameters `0xea1d70` (the
UpdateEngineParametersEvent listener) refreshes the written slot and posts the next UpdateEngineParametersEvent to the
ship at now + 8.0 + Random::FloatRange(TLS+0x318, 2.0) (the call at `0xea1e3b`): the delay comes from the calling
thread's word, which earlier consumers on that thread (presentation, camera-dependent effects) leave per client. In
one census a ship's travel drive engaged at tick 421 on both clients (TravelModeStarted, the same time), and its
flight model took the travel flag and speed at the next refresh: 574 on client 1 and 598 on client 2; another ship
left travel at 576 on client 1 only.

The call at `0xea1e3b` goes through a trampoline on a private page (`mov r8, rsi`: the ship, which the listener holds
in rsi from `0xea1e14`; then `jmp [rip]` to `erng_draw`) to the keyed draw: in admitted frames it runs on a private
state seeded from (tick, the ship's portable key) instead of the thread's word, which is left untouched. The page is
allocated within reach of a 32-bit displacement from the call. The same day a ship without a portable key (63 of 36188
draws in one run, equal on both clients) was given a fallback: it draws from (tick, its class vtable), the same for
every such ship of that class in that tick (counted as fallback). A ship whose vtable is not in the image, or a frame
before the session's snapshot load, draws natively (counted).

Pins: the listener in two blocks around its refresh call `0xea1d9a` (the motion watch may route that one), with our
displacement read as the original, and Random::FloatRange `0x14ddc90`. Written by compare-and-swap at arm (before the
first admitted frame), re-checked every gate tick (stop 136), restored at the stop. It shipped off by default and is
now a session default.

## 4 Nov

The Linux gate keys the same refresh with its own site, pins and patch (`ERNG_OWN_PLATFORM`,
`src/native/engine/linux/gate_engine_rng.h`); the domain, the frame test, the counters and the status are shared.

## 25 Nov: the load is keyed too

A save holds each ship's next refresh as a due event, and one due at the save's own game time is delivered in X4's
boot event passes, before the first admitted frame, where the draw took the thread's word. In a continued save the
next refresh of a wingman came at tick 249 on client 1 and 286 on client 2, every later one apart as well, and its
flight model took its leader's travel flag a refresh apart (the census's lone motion difference at 3600). Those
passes run at the frozen load time with the saved identities already imported, the same on every client, so the draw
is seeded from (tick 0, the ship's key) in a stream of its own (`ERNG_LOAD_STREAM`: (0, key, 2, 0, class); the class
fallback (0, 0, vtable, 3, none)), counted as load.
