# Stage 2 notes: each player's own object through a continue, and the polling twin (b)

Hand-over notes of agent storysat, 7 Dec 2026, for the agent that takes these after release 0.26.3. Nothing here is
built. The coordinator's decisions: stage 2 is a GO after 0.26.3, on its own branch, per slot with today's path as the
fallback; (b) waits for a rule per class of action (below) and the coordinator's review.

## Where 0.26.3 stands (the interim)

A continue (`x4ls continue`, `src/lockstep/launcher/milestone.py`) takes players 2..N's player objects (P_k) out of the
save copy, because X4 loads exactly one player. The gate builds a new P_k at the take, and the session's generated MD
(`md/x4lan_player_refs.xml`, from `continue.refs`, `tools/dev/native_gate_player_refs.py`) repoints what scripts kept
of the old ones, about 0.1 s after the probe names the players:

- plain variables, list elements (nested), group members, table values under a named key;
- the waiting sub-cues whose event listener was made at the load on the removed object are reset after the repoint:
  md.LIB_Generic's libraries (table `LISTENED`, also reached through an instance's static cue) and any script's own
  cues whose conditions name the variable (read from the scripts' definitions: game data, `tools/dev`, the overlay).

Proof: testmissions' matrix, run sst4 (7 Dec, branch contrib/ferrite-storysat-next11): enter_sector, approach_object
and destroy, owners p1 and p2, fresh, save1 and save2, all PASS; 13 of 13 lost listeners reset.

What the interim cannot fix, and stage 2 does:

- a table key holding P_k, or a value under a key that is not a plain name;
- a reference to P_k in an AI script's variables;
- every listener that is not in a waiting cue the definitions name (a listener made in actions, `event_object_*` on a
  value computed in conditions), and anything X4 itself keeps by the object's ID (its own lists, the mission manager,
  the UI);
- the MD error rows at the load ("Component 0x0 does not exist any more") before the repoint and resets.

## Stage 2: keep each player's object through a continue

### What X4 does at a load (read from the 9.00 atlas, not run)

- The component import (0x8e2ec0) does not connect a player component: it appends each one to universe+0x200, a
  scratch list used only during the load (0x8e5d20).
- `UniverseClass::Import` (0x8dc5f0) tests the count (about 0x8dca31; "Invalid number of players" when it is not 1),
  then uses entry 0 alone: it becomes the universe's player (+0x230), its camera, its macro global, and the one it
  connects. At the end of Import the list is destroyed and every entry's reference released.
- So relaxing the count test alone is not enough: a second player would be freed before MD loads, and which one is
  first depends on the save's file order.
- A player object's constructor and import (vfunc568) write globals while +0x230 points at that player: cockpit tint,
  input refresh, first-person refresh, the input counter at 0x38f4e80, universe+0x470. For some the last player
  loaded wins, for others the first. Connecting P_k would also repoint the universe's cameras (0x71a560; the same
  issue is handled in `players/on_foot/pilot_foot_body.h`).
- A player's per-frame update runs by walking the world tree, so a P_k that is held but not connected does nothing
  until the take.
- Only Import and the append touch +0x200. 1129 functions read +0x230; all expect one player, which is fine while it
  stays X4's own.
- MD loads after the universe and resolves `[0x...]` values through the universe's ID map (null for a missing ID):
  P_k must exist and be held by the end of Import. It needs no parent.
- Not every P_k is in a save: slots walking, in a suit, dead or absent are parked and left out. They keep today's path
  (build new, repoint): the choice is per slot.

### The plan (about a week)

1. A hook at the count test, pinned on both images (hotfix 634655 and 9.00): find X4's own player by its saved ID and
   put it first; take a reference on entries 1..N and record them by saved ID; cut the list to one entry. X4 then
   never connects or frees P_k. (1 day.)
2. Undo the globals the other players' imports wrote: snapshot and restore around their vfunc568, or run X4's own
   refreshes for player 1 again after Import.
3. At the take, adopt the loaded P_k instead of building one (`pslot_construct` / `vps_make` for k >= 2): reset its
   seat vector (+0x308), its control post (+0x6ab8) and its parent (+0x70). (1-2 days with 2.)
4. The join package's ID format gets an "adopted" form, so a joiner replays the same IDs. (1 day.)
5. `milestone.py` keeps P_k in the copy for adopted slots and does not restore inventory, research and blueprints a
   second time for them; `native_gate_player_refs.py` drops the P_k repoint for adopted slots (ships keep theirs).
   (0.5-1 day.)
6. Live tests (2-3 days), below.

The per-slot fallback: a slot whose P_k is not in the save (parked) or whose adoption is refused (a check fails) is
built new as today, with the interim repoint. The "saved IDs" step (build P_k with its saved IDs) only helps that
fallback; fold it in here rather than ship it alone.

Risks: the order of players in the list, the input and first-person state left by the imports, a stale seat after a
ship's death, the joiner's ID replay. Keep refitctl in the loop: it owns take+1, pilot_slots[0] resolution, the
PlayerController at load and X4's own player's parent and room at load. hostslot's continue (another PC hosting) and
resync's reload both go through the same path and do not depend on P_k being new; resync asked for a paused-resync run
among the tests.

### What the test-mission matrix must show (tools/dev/test_missions.py, docs/TEST-MISSIONS.md)

- Every cell of p2 (and a slot 3 run) at save1 and save2 PASS, with `after continue` refs all `ok` and `ping:heard`,
  and no "Component 0x0" lines at the load (the interim shows them before its resets; stage 2 must have none).
- `PLAYER_REFS` with nothing to repoint for adopted slots (ships only), and the same rows on every client.
- Situations beyond the interim: a second continue, a hot joiner after a continue, a paused resync, a host other than
  slot 1 (hostslot's), a slot parked at the save (walking or in a suit: the fallback path).
- prelude_continue stays PASS; sessions in sync; speed not below today's.

## (b) The polling twin for steps nobody owns

The world's scripts (nobody's, made at the game's start) poll "the player" in their conditions: 482 checkinterval cues
in 81 stock files read player.sector / player.entity / player.ship (story_criminal 39, diplomacy_intro 29,
mentor_subscription 29, story_paranid 26, thefan 22, story_boron 21, ...), and 92 approach handlers take the default
player.entity at their begin (story_yaki 31, story_paranid 11, terraforming 8, story_boron 7, gs_terran1 7, ...). In
a frame nobody owns these see player 1 only. 0.26.3 covers the named prelude approach steps only
(`tools/dev/native_gate_approach_players.xml`: the lowest player in reach fires through its relay, its scene is its
own); testmissions' `shared_approach` cell (a generic unowned step) stays red and is (b)'s measure.

The idea: when slot 1's check of such a poll fails, the gate checks it again in each slot k's scope (lowest first) and
runs the actions there: the polling twin of `pvehk_forward`. The coordinator's condition before building: list, from
the 482 polls, the classes of actions that follow them and propose a rule per class, because running a shared cue's
actions in slot k's scope can do the wrong thing where they assume the host. Not done yet. Classes to look for, with a
first guess at the rule (to be checked against the stock scripts):

- starts a scene (start_cutscene, show_notification of a call, speak): run in k's scope; the scene is k's
  (the shown-script rule of `players/missions/mission_owners.h` already presents a tree's claimed script for its slot);
- gives a reward (reward_player, add_money to player, unlock blueprints/licences): in coop the faction is shared, so
  once for the group, in k's scope; with factions, k's own faction;
- spawns near "the player" (create_ship / create_object with player.sector or player.entity positions): k's
  position, run in k's scope;
- offers or creates a mission (create_mission, create_offer): k's, claimed for k (mpp claims), as a personal offer;
- changes world state only (relations of factions, station or gate states, signals to other world cues): run once,
  scope does not matter, first slot that passes;
- reads player 1-only state that has no per-slot copy yet (player.age, player.money of the faction): leave to slot 1.

Method: grep the 482 cues' actions (atlas or the unpacked game data; local only) and count per class; then pick the
first scripts by what the user plays (the cadet start, the Boron and Terran stories).
