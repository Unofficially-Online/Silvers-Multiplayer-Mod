# Test missions

Small missions of our own, one per mission mechanic, so that missions per player, and above all missions that live
through a save and a continue, are tested one mechanic at a time: by script on a test PC, and by hand in a test
session. Test sessions only: nothing here is in a player's session.

- `tools/dev/native_gate_test_missions.xml`: the MD (script `TestMissions`). Each mission waits in the same stock
  library the stories wait in, by reference only (`ref="md.LIB_Generic.ApproachObject_Handler"` and the like, with
  their default `player.entity`). Its script name is not one of ours by the player references' rule, so a continue
  judges and repoints its references as it does a story's.
- `tools/dev/native_gate_test_missions.lua`: the script ops and the chat command.
- `tools/dev/test_missions.py`: the matrix runner and the table.
- A session has them when its overlay sets `native_gate_test_missions = true` (`--set native_gate_test_missions=true`
  to `build_play_overlay.py`, `x4ls continue` or an action test). `native_gate_players.py` then ships both files.

## The missions

| id | the player | waits in |
|---|---|---|
| `approach_object` | flies within 1 km of a ship 8 km off | `md.LIB_Generic.ApproachObject_Handler` (the cadet story's satellite and Mars accelerator steps) |
| `approach_area` | flies into a 1 km sphere 8 km off | `md.LIB_Generic.ApproachLocation_Handler` |
| `enter_sector` | is in another sector | `md.LIB_Generic.ReachedSector` (an event on the player object) |
| `destroy` | the object 4 km off destroyed | a listener on the object (`event_object_destroyed`) |
| `chain` | approaches an object, then flies into an area beyond it; a briefing of two steps, the guidance, a reward | `ApproachObject_Handler`, then `ApproachLocation_Handler` |
| `quick` | nothing: it completes 5 s after the accept with the stock end (`remove_mission ... activate="next"`) | every client's active mission must stay its own player's (`tm_active`), also after a continue |
| `wait` | nothing: the step waits 90 s | a `delay` |
| `protect` | the object 4 km off is not destroyed for 90 s | a listener on the object and a `delay` |
| `timeout` | nothing: the time limit (90 s, the HUD's countdown) runs out | `update_mission endtime`; it must FAIL (`why=timeout`) |
| `shared_approach` | a step NOBODY owns (made outside every scope, as a stock prelude step) near the owner's ship; the owner flies there while player 1 is far away | `ApproachObject_Handler` (default `player.entity`: player 1's) and a poll of `player.sector` and `player.entity.distanceto`; must fire once, for the owner (the coop rule) |

Each mission holds its player as a variable, in a list, in a table, in a group, as the library's parameter, as a cue
reference to the step, and as a listener registered on the object (`event_object_signalled object="$Player"`).

## Rows

Every client writes the same rows at the same game time:

    [X4LAN] TESTMISSION id=<id> tag=<tag> slot=<k> state=<state> step=<n> scope=<ok|wrong|unnamed> refs=<...> time=<player.age>

- `state`: offered, accepted, step1, drive, look, ping, done, failed, refused.
- `scope`: the frame's player is slot k's own (`global.$X4LAN_Players.{k}`).
- `refs`: what each way of holding the player names now: `var`, `list`, `table`, `group`, `lib` (ok, null or
  other), `cue` (the step's cue: alive, complete, cancelled), `ping` (heard, lost, or `-` before any ping).

## By script

    {tick,'tm_offer',ID,SLOT,TAG[,AXIS[,KM]]}   every client's plan, same tick: the offer, inside slot SLOT's scope
    {tick,'tm_accept',ID,SLOT,TAG}              the owner's plan only: the briefing's Accept
    {tick,'tm_drive',ID,SLOT,TAG}               every plan: the step done (the owner's ship put at the target)
    {tick,'tm_look'[,SLOT]}                     every plan: every mission's row (state=look)
    {tick,'tm_ping'[,SLOT]}                     every plan: each mission signals its player object; its listener answers
    {tick,'tm_shared',ID,SLOT,TAG[,AXIS[,KM]]}  every plan: a step nobody owns, its target near slot SLOT's ship
    {tick,'tm_activate',ID,SLOT,TAG}            the owner's plan only: that mission made active (the mission manager's Set active)
    {tick,'tm_active'}                          each client's own read: its player's active mission and that mission's
                                                owner (UI_REPLAY_SCRIPT ... op=tm_active result=active=<id> owner=<k> name=<name>)

AXIS is `+x`, `-x`, `+z`, `-z`, `+y` or `-y` (the target's direction from the ship); for `enter_sector` it is a
sector macro. TAG tells two missions of the same id and slot apart.

## By hand

In a test session's chat (Enter, then the line):

    /testmission                    the ids and the commands
    /testmission approach_object    offer it to yourself (a target 8 km along +x; '/testmission approach_area -z 12')
    /testmission accept             accept your test offers (or take one in the Mission Manager)
    /testmission go approach_object put your ship at the target of your last one of that id
    /testmission look               every test mission's row in the log
    /testmission ping               every test mission's listener on its player

Then save (the Multiplayer page's Save), continue the save (`x4ls continue`), fly to the target, and read the
`TESTMISSION` rows of `x4lan` in each client's log.

## The matrix

    python tools/dev/test_missions.py list
    python tools/dev/test_missions.py plan --cells "approach_object,approach_area:1,2:fresh,save1"
    python tools/dev/test_missions.py run --name tm1 --cells "approach_object,approach_area:1,2:fresh,save1" \
        --session-dir SESSION --gate-dll DLL --machine big --slot big-a
    python tools/dev/test_missions.py report --name tm1

Cells are `MISSIONS:OWNERS:SITUATIONS` groups joined by `;`. SESSION is a made session folder (`x4ls new-session`; the
release check's cadet sessions serve: `cadet-2p-...` for owners 1 and 2, `cadet-3p-...` with owner 3). Commit first:
the test PC plays a git archive of HEAD (`--tree COMMIT`: a run name holds one tree there; the runner refuses a tree
whose MD, Lua or launcher differ from this checkout's). Write a TAKEN line on the slot board before a run and RELEASED after.

One run is a chain of sessions, each under 17.5 minutes (`.local/tm/NAME`):

- **A**: the session; player 2 (and 3) put into other clusters (players apart; `--together` keeps them at the
  start); every cell's mission offered and accepted; each owner makes one waiting mission of its own active (its
  longest-lived drive mission); then the `quick` missions one at a time: accepted, made active, ended 5 s later while
  the other player's mission is active, every client's active mission read after each end; everything looked at and
  pinged; the `fresh` cells driven; if a cell goes through a save, client 1 saves (`mp_save tmA`).
- **B**: `x4ls continue` of that save, made on this PC (no X4) with B's plan; every mission looked at, pinged and
  looked at again; the `save1` cells driven; a save again if a cell goes through two.
- **C**: the continue of B's save; the `save2` cells driven.

Situations: `fresh`, `save1` (one save and continue in the middle of the step), `save2` (two). Not built yet, shown as
not-run: `host_other` (the continue hosted by the other player), `absent` (the owner stood in, then back), `join`
(a hot join or a resync reload in the middle).

A cell passes when its mission was offered, accepted and waiting in A, and done after its drive (or its timer) in its
last session, in its owner's scope, and, after each continue, every way of holding the player still names the owner's
player object (`var`, `list`, `table`, `group`, `lib`) and the listener on that object still hears (`ping`); a step done
with a broken reference fails with what broke (`timeout`: failed at its limit; `quick`: no client's active mission
another player's, and at least one mission active to judge; `shared_approach`: fired once, for the owner). The timer
missions' time grows with the situation (90, 240, 420 s), so a timer is still running at each save, and each session
lasts until its timers end; the table names the first failing row and, after a continue, the references at the first
look. A session line says whether the clients stayed in sync (no DESYNC, every client's `WORLD_HASH` equal) and wrote
the same `TESTMISSION` rows, and counts the MD errors of the script and `Component 0x0` lines.

## What the cells measure (7 Dec)

- `save1`/`save2` of player 2..N, `list`, `table`, `group`, `ping`: a continue takes players 2..N's player objects
  out of the save and the session's MD repoints plain variables about 5 s later (`PLAYER_REF ... result=repointed`);
  references inside lists, tables and groups are not repointed, and every event listener registered at the load on
  the removed object is lost ("Component 0x0 does not exist any more"). Stage 2 (each player's object kept through a
  continue) is their fix.
- `quick`: storysat's class 1 (another player's mission made active when one's own ends).
- `shared_approach`: storysat's class 3 for any unowned step; the 0.26.3 fix covers named prelude steps only, so this
  cell stays red until the polling twin for unowned cues.

## Adding a mission

1. MD: a cue `M_<Name>` under `Accept` (`onfail="cancel"`, `check_value $Id == '<id>'`) that makes its targets, sets
   the objective, `$StepCue` and `$State='step1'` (then `TM_Row`), with a child `ref=` of the stock library and a
   success cue that includes `TM_Done` (a failure cue: `TM_Failed` with `$Why`). Add the id to `$Ids` in `Offer`, and
   what `tm_drive` does for it in `Drive`.
2. Lua: the id in `M.IDS`.
3. Runner: a `MISSIONS` row (and its targets' places in `AXES` or `SECTORS` per tag).
4. `python -m unittest discover -s tests -p test_test_missions.py`; with `X4LAN_MD_XSD=1` the MD is checked against
   the game's md.xsd (local x4-re copy).
