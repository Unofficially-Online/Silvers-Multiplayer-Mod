# Mode tint: history

What was found, and why the code is the way it is. The module:
`src/native/engine/presentation/ui/mode_tint.h`. Newest last.

## 3 Dec: player 2 got no orange travel tint (0.25.1, a two-PC game)

X4 tints the cockpit while the player's travel drive, long-range scan or scan mode is on. md/modes.xml's Modes.Start
runs `set_cockpit_tint` with libraries/colors.xml's `playeractivity_travel` (orange_dark_glow, the orange UI effect),
`playeractivity_longrangescan` (cyan_bright_glow) or `playeractivity_scan` (magenta_dark_glow). At the mode's end it
runs `set_cockpit_tint resettodefault sethudcolors`. Those cues hear `startactivity` on player 1's object only, and the
session keeps their frames slot 1's (mission_owners: Modes is among the notice scripts, shown on client 1 only). A
player 2..N's modes are set by the UI replay's adapter without MD: its client heard its mode sounds
(native_gate_ui_replay_core.lua S.mode_sounds, 1 Dec) but its cockpit was never tinted.

## What X4's action does (X4 9.00)

Scripts::SetCockpitTintAction's execute (0xc08b80, pinned whole) writes a set of globals the cockpit's drawing reads:
the colour as four floats at 0x6adfb40 (red, green, blue from the colour's bytes times 1/255, then 0), the frequency
0x6adfb50, the end frequency 0x6adfb54, the amplitude 0x6adfb58, the duration 0x6adfb60 (-1 none) and its start
0x6adfb68. A named colour comes from the colour map `[0x6cf1588]` with the colour-blind modes applied: 0x1238c20
(map, &argb) is that transform for a colour given by bytes (the action's r/g/b form). `sethudcolors` calls the HUD's
colour object (`[[0x6cf1520]+0x3b8]`) slot 0x340 (r, g, b), or slot 0x348 at the reset.

## The module

`gate.mode_tint(activity)` does the same on this client for its own slot's mode. The probe calls it when the receipt
shows its own slot's activity change, at the moment its mode sound plays. 1/2/3 set the mode's colour (colors.xml's
bytes of 9.00 through X4's colour-blind transform), steady: frequency and amplitude 0, so the pulse md plays while the
travel drive charges is left out. 0 is X4's reset with the HUD's colours back. It acts only on a client whose own slot
is 2..N (client 1's player has md/modes.xml) and only on the frame thread; nothing reaches the simulation.
`gate.mode_tint_look()` reads the tint as the cockpit sees it (tests: player 2's screen tinted, player 1's not).
