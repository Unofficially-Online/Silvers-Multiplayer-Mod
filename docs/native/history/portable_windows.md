# Portable windows: history

What was found, and why the code is the way it is. The module: `src/native/engine/core/net/portable_windows.h` and
its Lua part `core/net/lua/portable_windows_lua.h` (were `lockstep_portable_windows.h`, `lockstep_portable_windows_lua.h`).
Newest last.

## 2026-10-27: read-only exporter
A default-off, read-only semantic snapshot at the joined main FrameTick gate: no extra engine patch, getter, registry
enrollment, normalization or option bit. Physical selectors and the two noncanonical clocks are local hold guards,
never part of the cross-platform identity or of the portable bytes. Each frame is sampled twice and kept only when
both samples and the hold guards agree. Published frame bytes are immutable; the Lua reads never resample native
state or call X4's lazy transform or shield getters.

## Clocks
Only the owned fixed-dt word differs in FrameTick. X4 updates game, real and unpaused time at three places in it;
a read-only getter of the unpaused real time is pinned as well. The portable contract and its validators are fixed
at 1/60 s, so the exporter refuses any other step rate.

## References
The existing runtime-to-saved index permits aliases; portable references require the inverse to be unambiguous too,
so the exporter keeps its own inverse index, filled only by the native import observer.

## Status after a failed start
A failed frame zero may never adopt the loaded UI thread (issued is still zero). The status method then reads only
our own state and neither adopts that thread nor grants it control or export authority.

## 2026-10-29: stopped
See portable_wire.md: the mixed line stopped. No probe or tool calls the Lua methods any more.
