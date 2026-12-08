# UI reload hold: history

The module: `players/ui_reload_hold.h` (one of stock piloting's native pieces). Newest last.

## 11 Nov: a UI reload ended a client's session

What X4 does (pinned 9.00): one byte (`0x3d19908`) asks for a reload of the whole UI. It is set by
- the Lua call ScheduleReloadUI (`0x2bc080`; the stock helper.lua calls it when a menu's view cannot be made),
- SetHUDScaleOption (`0x24d930`) and SetMenuWidthScale (`0x24f9a0`), the "uiscale" option (`0xb46270`),
- the input action that toggles controller mode (`0x122c8ed`, which also flips the byte MD reads as
  player.input.controller),
- the /reloadui chat command (`0xac019f`),
- a graphics event of type 1 in the queue `0x9fdc20` drains (a device or window change).
UniverseFrameUpdate acts on it at `0x9fe75a`: `cmp byte,0 / je 9fe771 / call ab1c40` (the reload) `/ mov byte,0`.

A reload ends the Lua state the probe lives in. The probe then booted a second time inside the session, its arming
was refused and the client left (the relay's stall drop). Two sessions were lost to a window resize the same day.

The fix: from the first live pass of the pilot window (take + 1, when every reload a start needs is long over) to the
stop, the `je` is a `jmp` (two bytes at `0x9fe761`): X4 neither acts on the flag nor clears it. With the other native
pieces at stop + 1, and on any abort, the bytes go back before X4 runs on, so a held reload happens in X4's first frame
after the session. No resume of the probe is attempted. The second flag next to it (`0x3d19909`, `0xab2600`) is left
alone. A session default since then.
