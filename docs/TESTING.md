# Testing

## Feature matrix

The feature matrix is the regression gate for player features. It runs the features that players use every day as
live two-client scenarios on the second test PC against one build, and writes one table per build. The owner's
13 Dec 2026 playtest is the reason it exists: desync fixes in 0.26.5.7 and 0.26.5.8 passed their own tests, but player 2
could no longer sit in chairs or talk to traders and faction representatives, and no test covered those features.

**Release rule: no installer goes to the owner or to players without a green matrix on that exact kit (the DLL and
the commit that go into the MSI).** If a cell fails, the build is held. A cell that fails on the last release too is a
known gap. Name it in the release notes. A cell that passes on the last release and fails on the candidate is a
regression and blocks the release.

### How to run

    python tools/dev/feature_matrix.py list                      the cells, their rows and scenarios
    python tools/dev/feature_matrix.py run --kit KIT --rows A,B  one build (KIT: a folder with KIT.txt + native/x4lan_gate_64.dll)
    python tools/dev/feature_matrix.py run --kit KIT --commit SHA --cells A3,B1
    python tools/dev/feature_matrix.py table .local/fm/BASE/results.json .local/fm/CANDIDATE/results.json
    python tools/dev/feature_matrix.py gate --kit KIT [--pairs 'SLOT|PROFILES|LANES|PORT|NAME;...']   the release gate
    python tools/dev/feature_matrix.py rescore .local/fm/LABEL   the cells again from the reports (after a rule change)

`--commit` is needed when the kit's `checkout` names a public release commit that this repository does not hold. In
that case, give the internal commit of the same source. Results go to `.local/fm/<label>/` (`results.json`, `table.md`,
`runner.log`, one `*-report.txt` per run). `table` prints each build's table and then lists the regressions of every
later build against the first one. The exit code is 1 when any cell is FAIL or ERROR.

Each scenario runs from the build's own tree, a detached worktree of the commit under `.local/fm-trees`. That way the
build's own Lua, MD and replay ops are tested, and the matrix's extra scenarios are added on top
(`tools/dev/feature_matrix_scenarios.py`). A run does three steps:

1. `action_tests.py run SCENARIO --overlay-only` builds the overlay.
2. `laptop_run.py push` and `laptop_run.py x4ls ... play` start two windowed clients on the second PC. The clients use
   the matrix slot's disposable profiles and a 150 ms emulated round trip. Each job is capped at 17 minutes.
3. `action_tests.py report` reads the fetched `client<k>/engine-output.log` files.

Each check line of the report goes into the cell of the player that it names.

### The release gate

**The release gate is more than this command.** A candidate is green only when all of these hold:

1. the feature matrix gate is green on the second PC (`gate --machine second`: action cells and window-click cells);
2. its main-PC half is green (`gate --machine main`: the cells that need a real key or mouse, B2i and B5i so far);
3. the start check passes on the packaged kit, with one host Resync in place (the lobby flow; a live agent runs it
   for each candidate);
4. the chair REPLAY row behaves as expected: a journal replay of the recorded chair-after-undock failure fails on
   the old DLL and passes on the candidate. It needs a slot with three X4.

The gate command prints these other items at its end, so a green matrix is not read as the whole gate.

`gate` runs rows A and B in both kinds: seven scenario runs of about 21 minutes each. It runs one worker per pair of
the second PC, so one pair takes about 2.5 hours and three pairs take about 65 minutes. The results are merged into
`.local/fm/<label>-gate/`. The exit code is 0 only when every gate cell passes for both players, 1 when any cell is
FAIL or ERROR, and 2 (INCOMPLETE) when none failed but a cell is RIG, MANUAL or NOT RUN. An incomplete gate is not
a pass: fix the rig and run the gate again. The gate does not yet cover the start of the installed kit or a host
Resync in place. Those are checked by the lobby start check.

### Two kinds of cells: action and input

Every feature has an **action** cell and, where a player's click or key matters, an **input** cell.

- **action**: the scenario replays the stock menus' calls and X4's own actions below the input capture (for
  example `seat_look`, `person_talk`). A PASS means the session and the game do the feature for that player.
- **input**: the rig only aims, and the click or key comes into the test client's window, as a player's would.
  `tools/dev/fm_input_driver.py` runs beside the clients and reads request rows (`fmrq_*`) from each client's log.
  On the second PC only window messages reach X4, through `tools/dev/ui_window_input.py`, because that PC's console
  session is locked and SendInput does not reach a test client. A cell there that needs a real key press is RIG by
  rule and has to run on the main PC (`--machine main`). `ui_window_input.py` reads the import slots it redirects
  from the running X4.exe and refuses when a slot does not hold the user32 function.

A cell passes only by an objective rule read from both clients' logs, for example `UI_TALK ... result=asked`, the
conversation's owner, or the seat's occupied state. A cell is **RIG** when the rig, not the game, is at fault. An
input cell that no player passed is RIG too: player 1 gets the same input in the same run and is the control. RIG
cells are fixed and run again; they are never counted as a pass or as a regression.

### The rig's aim

The seat look and the walk-up talk's last aim are the matrix's own closing search, `tools/dev/fm_rig_aim.lua`.
`feature_matrix.py` copies it into the tree under test as `tools/dev/native_gate_bot_zz_fm_aim.lua`, so the overlay
loads it after the build's own seat look. It is only in the test rig, never in a player's game.

- The search pulses X4's walking look axes, FP_YAW and FP_PITCH, about 0.016 and 0.014 rad a pulse. It does not use
  the turn keys, which move about 0.23 rad a step. The crosshair is read every tick. At the first hit the pulses stop
  and the view settles. If the crosshair still names the target, the result is `aimed`. If the view ran past a narrow
  box, the search goes back at half the pulse value, then half again (0.5, 0.25, 0.125), and then carries on with the
  raster. The number of steps is bounded.
- **Seat**: one turn of the build's own key look, then whole turns of the yaw axis at the start's pitch and one a
  little lower. A player who is already seated ends at once with `result=seated`. A6 needs two clicks on the seat per
  stage, because the first click on a chair that X4's pilot holds only sends the pilot away. The action cells look up
  to three times per stage. The input cells aim and click three times (`fmrq_wclick_<stage>a/b/c`).
- **Person**: the build's turn phase with its fine corrections capped at 6, then rows of yaw sweeps 0.45 rad to each
  side. Each row is a little lower than the last, and the first sweep goes toward the side the facing error points to.
  The click after the aim is the build's own click.
- When the search does not aim, the result is `aim_failed`, in rows `fm_aim aim_failed why=raster_end|limit|unstable`,
  `seat_look result=aim_failed` and `talk_failed aim_failed`. The report marks that cell RIG, never FAIL. Each
  `fm_aim` row also gives `yaw_moved` and `rate`, the facing's net turn per net yaw pulse. A rate near 0 means the axis
  did not turn the player. The tests in `tests/test_fm_rig_aim.py` drive the search with a simulated view in LuaJIT.
  They do not show how X4 moves the view.

### Cells

| cell | what it proves | scenario |
|---|---|---|
| A1 | the player sits in its own ship's pilot chair while docked: the seat's look and click, then the interact menu as a fallback. The table says which one seated the player: "(by click)" or "(by Take Command)" | dockseat |
| A2 | the player gets up while docked and sits down again | dockseat |
| A3 | after the ship undocks with the player seated, the player gets up in space and sits again (the open Hyperion case) | dockseat |
| A4 | in space: up by the key, the key again while standing does nothing, sit by look and click, up again | getupkey --near |
| A5 | the player takes the chair of another ship of its faction | MANUAL (no scenario yet) |
| A7 | the interact menu's "Take Command of Ship" alone (no chair click): docked, again, after the undock | dockseat --via menu |
| A8 | the chair taken by talking to the NPC pilot in it (its "take control" line) | MANUAL (no scenario yet) |
| A6 | the chair by its own look and click, read before the interact menu's "Take Command of Ship" could seat the player (the action kind of A1-A3 falls back to that menu) | dockseat |
| B1 | the player walks onto the dock's transporter pad, rides to Trader's Corner, aims at a person within 15 m and clicks; X4 starts the conversation and it belongs to that player | onfoottalk --players 1,2 |
| B2 | item trader: comm, its wares, buy one piece; the player's own inventory changes | itemtrader |
| B3 | faction representative at the headquarters: comm, buy a blueprint and a licence | reps |
| B4 | player 2's Escape and map do not end player 1's conversation | convmenu |
| B5 | dialogue choices by number keys (input cell: the key on the real keyboard; the mouse on the wheel is still open) | talkinput |
| C5 | the player goes out in the spacesuit and back into its own ship | getupkey --near |

Every run also checks the session for each player: no client stopped, the relay saw no error, the player's chain ran
to its end, and the clients stayed in sync at every tick, with the whole world hashed every 1,800 ticks. A failed
session check fails every cell of that run.

### What the matrix covers and what it does not

The scenarios replay the stock menus' calls and X4's own actions on every client, in the same way that a person's
input is replayed in a real game. `seat_look` and `person_talk` aim X4's crosshair through the mission bot and click
through X4's own action. A PASS of an action cell therefore means that the session and the game do the feature for
that player. Whether a player's click or key reaches X4 is the input cell's question (see above).

Rows C (move), D (fly), E (world) and F (session) are added as their scenarios are wired in. The scenarios for most
of them already exist in `tools/dev/action_tests.py` (rooms, elevator, hack, modes, map_travel, course_pos,
stationbuild, rules, orders, leave) and in `tools/dev/release_check.py` (the first mission and the mission manager).
