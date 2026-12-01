# Mission bot: rules and readers

The mission bot (`tools/dev/native_gate_mission_bot.lua`, the `bot` script op of `tools/dev/mission_sweep.py`) plays
a mission the way a person does: every reading it reads the mission and its objective, then asks its rules in order
and the first rule whose `when(ctx)` holds answers. The behaviours live in files of their own,
`tools/dev/native_gate_bot_<key>.lua`, loaded in name order after the module; their tests are
`tests/test_mission_bot_<key>.py`, and every test world loads every rule file.

This document is the one place that says which rule owns which situation. Thirty-four behaviours were written at the
same time, merged on 23 November 2026 and made one bot on 24 November (branch `contrib/ferrite-bot-integration`);
where two rules could answer the same situation, the sweep's backlog and its checked playbooks (kept under
`.local/mission-sweep/`, not in Git) named one owner, and the others step aside by their `when()` or by an order of
their own. A tie between two rules of the same order that can both hold is never left to their names.

`tests/test_mission_bot_integration.py` keeps this document honest: every registered rule and reader must have its
row here with its order and file, and the only orders two rules share are the groups listed under
[Shared orders](#shared-orders). A new rule file that takes an order another rule has must show here that the two
never hold together, or take an order of its own.

## A reading, step by step

1. The mission: the newest one (the first that was not there at the last `offers_mark`), made active once.
2. The objective: its text, progress, wares (`M.wanted_wares`), first target and the target's class.
3. The target, for an object: `M.read_object` (sector, hostility, distance, the mission words' fight, follow and
   dock wishes, the range). `ctx.near` holds within the range, or when the ship is docked where the target is
   (`ctx.docked_here`: the dock itself, or a person, module or ship aboard it; not a target to fight).
4. The readers, by order then name (below). A reader that raises is named in the row (`reader_error=`).
5. The gift of the wares a mission with hand-in words wants (the BotGive cheat), unless a reader keeps it back
   (`ctx.give_skip`).
6. The rules, by order then name: the first whose `when(ctx)` holds answers with `act(ctx)`; none: `wait`.

What the module gives every rule besides the reading's fields (its header lists them all): `ctx.talking_with(id)`
(a talk with this person under way, the built-in talk's or a talker's: `X4LAN_MISSION_BOT.talker{name, with}`),
`ctx.tap(key, ticks)` (a key of the replay set held, one slot per bot), `ctx.brake()` (one decelerate tap that takes
back one of `close_in`'s), `M.reading(ctx)` (whether a reading built the ctx), and `X4LAN_MISSION_BOT.stopper{name,
stop}` (what a rule holds is let go when the bot ends; a per-tick work in `ctx.state.docker` gets its `release()`).

## Rules

Order, then name: the order the rules are asked in. "Steps aside" names what a rule leaves to another one where both
could hold; a rule asked earlier simply answers first.

| Order | Rule | File | The situation it owns | Steps aside for |
|---:|---|---|---|---|
| 0 | cutscene | native_gate_bot_cutscene.lua | a full-screen cutscene, and one reading after it: the bot waits, never Escape | nothing: it is asked first |
| 5 | escort_release | native_gate_bot_escort.lua | a God cheat's minimum hull to lift (the escorted ship no longer the target, or another mission) | one reading only |
| 6 | mining_release | native_gate_bot_mining.lua | the magnet held or the turrets in mining mode while no mining rule answers any more | one reading only |
| 40 | talk_answer | native_gate_bot_talk.lua | a question on the target monitor (a call, a hand-over, a fleet ship) not yet answered, no conversation running, this player's | the conversation itself |
| 41 | tutorial_hint | native_gate_bot_tutorial.lua | a tutorial hint that waits for a person: read, paged, closed | the call answer (a call asks for 10 to 20 s) |
| 45 | talk | native_gate_bot_talk.lua | a running conversation the driver plays: its own call's, the built-in talk's, an answered call's; another rule's talk only for a policy, ware or highlighted choice, or after its grace | another rule's own talk during the grace |
| 48 | thread | native_gate_bot_thread.lua | a thread or a submission waiting for its turn: the active submission is played by asking the other rules on its own reading | calls and conversations |
| 50 | suit | native_gate_bot_suit.lua | a spacesuit job within reach (repair, use spacesuit, EMP, limpet, trigger, leak scan, module look), a suit trip under way, a suit left out | a docked ship (undocking is another rule's); claim's suit trip |
| 60 | tutorial_step | native_gate_bot_tutorial.lua | the first step of the running tutorial's table that holds (hint, briefing step, objective type, menus) | hints and calls |
| 61 | ship | native_gate_bot_ship.lua | a storage or passenger gap for the mission's wares or people: a fitting ship bought and boarded; its plan under way. The trade rule's wares are a gap only when the hold needs more than `M.BOT_SHIP_TRADE_TRIPS` loads for them; yards no flight reaches are left, and the rule gives up after `M.BOT_SHIP_FLY_YARDS` | tutorial_step (also on the missions a tutorial makes) |
| 70 | trade | native_gate_bot_trade.lua | a trade job (supply, restock, large supply, the briefing's wares): buy, pick buyers, multi-trip; a restock station whose offers are unread (unknown to the player) from its briefing steps; the objective's own station in another sector by the mission's guidance (Shift+A) | the ship rule's gap; barter wares (the barter phase) |
| 80 | build_plot | native_gate_bot_build.lua | a sector objective whose text names a plot size: the plot reserved and its licence paid | (shared order, exclusive) |
| 80 | craft | native_gate_bot_craft.lua | an objective of type craft whose product the catalogue knows: the ingredients, the craft | (shared order, exclusive) |
| 80 | escape | native_gate_bot_escape.lua | an objective that asks to get away (type retreat, or an escape phrase in its text) in a ship: undock, guidance, away, boost, travel drive | a spacesuit (the suit's rules); the objective types of other jobs (`BOT_ESCAPE_NOT_TYPES`: protect, talk-to, dock, fight, scan ...) |
| 80 | guild | native_gate_bot_guild.lua | a guild's intro mission (the guild reader): the contact, the office, the subscription talk and fee | (shared order, exclusive) |
| 80 | guild_goal | native_gate_bot_guild.lua | a guild goal while no mission is listed (`ctx.kind` goal) | (shared order, exclusive) |
| 80 | research | native_gate_bot_research.lua | a research objective (type research, or a named research at the headquarters) | (shared order, exclusive) |
| 81 | craft_bench | native_gate_bot_craft.lua | the crafting bench's step (its text in the objective): the bench menu | the craft objective (80) |
| 82 | undock_place | native_gate_bot_dock.lua | docked, an objective without a target object that is not done docked: the docked menu's Undock, its ways | the rules at 80-81 that are done docked or leave their own way; a passenger's wait (`ctx.passenger_wait`) |
| 83 | npc_leave | native_gate_bot_npcforce.lua | after an NPC location mission was taken in person at a station (`state.npc_taken`): leave that station unless the objective is aboard it | undock_place (82): a place objective's undock |
| 84 | board_rearm | native_gate_bot_board.lua | turrets a boarding disarmed, re-armed once no boarding needs them | a boarding under way |
| 85 | board_operation | native_gate_bot_board.lua | a boarding operation running on its ship (the bot's or MD's): held by it | board_rearm |
| 86 | collect_loot | native_gate_bot_collect.lua | a drop near the ship in the loot window after a kill or an opened lockbox | the boarding rules; a hostile within fight range |
| 89 | guard_prey | native_gate_bot_guard.lua | a fight objective without a target object whose prey (the hunt reader's) is within the guard's leash of a protected object: fought with the guard's line check, flown to with the guns off beyond the fight range; the protected object itself as the prey: guns off | nothing: the hunt (90) leaves such prey to it (`M.guard_owns`) |
| 90 | hunt | native_gate_bot_hunt.lua | a fight objective without a target object: the nearest prey of the opposing faction, the station's traffic, a hop to the faction's sector | the loot window (86); prey near a protected object, or the protected object itself (guard_prey, `M.guard_owns`) |
| 91 | tutorial_hold | native_gate_bot_tutorial.lua | a held tutorial's own objective without a target: wait for its hint or timer | the objective types its table excepts (modes: find, scan) |
| 92 | barter | native_gate_bot_barter.lua | a barter mission (the barter reader's phase): dock at its station, its own wares, wait for the transfer | a fight; another step of the mission |
| 93 | claim | native_gate_bot_claim.lua | a claim or secure objective on a claimable ship (marines, or the suit), and a claim's suit trip until the player is home | any other objective on a claimable ship |
| 94 | passenger | native_gate_bot_passenger.lua | a known passenger mission: the passenger's container docked at, the come-on-board talk, the ship menu, its waits, a dockable destination ship | later objectives on the same person (the hand-in's) |
| 95 | deploy | native_gate_bot_deploy.lua | deploy and coverage objectives, and a find whose step names a mineable ware (resource probes) | (shared order, exclusive) |
| 95 | handin | native_gate_bot_handin.lua | an item hand-in (deliver, acquire_ware, or the hand-in words with the item in the text): the full amount, the person's station, its talk | talk-to and fly-to steps (the dock and talk rules); cargo wares (trade, station) |
| 95 | mining | native_gate_bot_mining.lua | a harvest (pickup or collect at a place, a progress bar, a mineable ware): the own miner, the mining laser | deploy's resource find |
| 95 | plot_race_start | native_gate_bot_plot_welfare.lua | the time trial's start: hold position, look at the first ring, the countdown's wait | (shared order, exclusive) |
| 95 | plot_terraforming_project | native_gate_bot_plot_terraforming.lua | a terraforming mission's project objective at the headquarters | (shared order, exclusive) |
| 95 | scan_any | native_gate_bot_scan.lua | a scan objective at no object (GM_Scan: any ship carrying a ware) | fight missions |
| 95 | search | native_gate_bot_search.lua | the find of an area (objective find, the cadet's custom search): guidance, long-range scan pulses, legs | intelligence and guidance missions (track), resource finds (deploy), a suit |
| 95 | track | native_gate_bot_track.lua | a moving guidance (guidance missions, intelligence finds) and an intelligence fly-to on a ship (followed, guns off) | resource finds (deploy) |
| 96 | claim_aboard | native_gate_bot_claim.lua | a claim objective on a ship's control room: docked at that ship, up from the seat there | (shared order, exclusive) |
| 96 | track_band | native_gate_bot_track.lua | a track objective on an object: the distance band behind it | (shared order, exclusive) |
| 97 | fleet | native_gate_bot_fleet.lua | a fleet delivery step (ships of a class to a circle: bought, ordered, waited for, handed over); its brake after the step | the rules at 93-96 |
| 98 | hold | native_gate_bot_hold.lua | patrol, wait and await objectives (and defend at a place) that no rule before it took | the rules at 91-97 that act during their own waits |
| 99 | dock_stay | native_gate_bot_dock.lua | docked, an on-foot step at the dock (pickup, hack, sabotage) or an embark or disembark nobody took: stay | hold (wait, await), passenger (its waits) |
| 100 | place | native_gate_mission_bot.lua, wrapped by native_gate_bot_deploy.lua | an objective at a place: the guidance autopilot; there the deployables of a deploy word mission (the wrapper: none on a find or fly-to that is no resource find) | every rule above |
| 150 | foot | native_gate_bot_foot.lua | a person to meet on foot (no comm, the comm way moved nothing, or docked at the person's station), a talk-to station's office, a hack, the way back to the seat | the dock rules while they dock at its station or leave another dock; a person aboard a ship |
| 190 | crew | native_gate_bot_crew.lua | a crew request at a station: hire, deliver | (shared order, exclusive) |
| 190 | talk_aboard | native_gate_bot_talk.lua | a person aboard where the ship is docked, the conversation free: the comm call | foot (a person on a station is met by its errand first) |
| 191 | talk_hold | native_gate_bot_talk.lua | a dialog or menu left aside for the rule that opened it: held | the rules that choose in their own talks (guild, passenger, hand-in, foot, crew) |
| 200 | undock | native_gate_bot_dock.lua (replaces the built-in) | docked with an object target that is not aboard this dock: the undock ways | a talk with the target under way; objectives done docked |
| 210 | board | native_gate_bot_board.lua | a boarding objective on a ship: marines, hull threshold, the operation | an operation under way (85) |
| 240 | escort | native_gate_bot_escort.lua | a non-hostile ship to escort, protect or follow (or a protect anchor) and its attackers | the guard's protected object (other than escort and follow objectives) |
| 240 | station_fight | native_gate_bot_station.lua | a station or a station's part to fight: parts first, stand-off, God | a docked ship |
| 245 | guard | native_gate_bot_guard.lua | a protected object (protect step, rescue) in the sector: its whole situation (`M.guard_owns`), near or far. Watched; its attackers and the objective's hostile targets fought with a line check; the leash; with the objective's target out of reach, the nearest of its group within the fight range (the targeting reader's pick), with the same check; nothing in reach: it stands aside and the approach flies with the guns off. An attack on a ship that is not hostile, to a hull threshold | escort's own escort and follow objectives; other objectives on the protected object (claim, board, dock at, talk to, scan, repair); hostile attack targets (the fight); lockboxes (subtarget_lockbox) |
| 246 | subtarget | native_gate_bot_subtarget.lua | a subsystem (turret, engine, shield, lock) as the target, or a ship whose objective names its parts | (fight objectives only); a ship target in the guard's situation (`M.guard_owns`) |
| 247 | subtarget_lockbox | native_gate_bot_subtarget.lua | a lockbox to open within 5 km: its locks shot, never the box | an objective drop (collect) |
| 248 | subtarget_standoff | native_gate_bot_subtarget.lua | a rigged asteroid field (anywhere in the sector) or an L or XL hull within 5 km to destroy: held at the band's distance | a hull whose parts the objective names (subtarget); an unlock objective; the guard's situation (`M.guard_owns`) |
| 250 | build_station | native_gate_bot_build_station.lua | an empty player-owned station to build: plan, budget, builder | (shared order, exclusive) |
| 250 | dock | native_gate_bot_dock.lua | a person aboard a station or an L or XL ship, and the station or L or XL ship of a dock-at, talk-to or pickup-person objective: flown to and docked at | a talk with the person under way; a station the built-in station rule docks at (hand-in words or wares); after two failed flights, the built-ins |
| 250 | targeting | native_gate_bot_targeting.lua | a fight with more than one target, a person to kill (in his ship), a patrol's group, the fight latch | the guard's situation, near or far, by its when() (`M.guard_owns`: any pick while a protected object is in the sector), not only what the guard takes first by its order; the subtarget rules (246-248) are asked before it |
| 260 | targeting_hold | native_gate_bot_targeting.lua | a defend, guard or escort step with a friendly target near, in a mission with fight words: hold fire | the guard (protect steps) |
| 270 | plot_race_ring | native_gate_bot_plot_welfare.lua | a ring of the time trial: flown through | (shared order, exclusive) |
| 270 | plot_thefan_finish | native_gate_bot_plot_thefan.lua | the Fan's finish line (and its teleport step): flown through | (shared order, exclusive) |
| 275 | plot_mentor_anomaly | native_gate_bot_plot_mentor.lua | the mentor's anomaly to fly into | (shared order, exclusive) |
| 275 | plot_thefan_tide | native_gate_bot_plot_thefan.lua | the Fan's Tide anomaly: waited at while closed, flown through when open | (shared order, exclusive) |
| 275 | plot_welfare_anomaly | native_gate_bot_plot_welfare.lua | the welfare plot's anomaly (find Drek, the traversals) | (shared order, exclusive) |
| 280 | scan_leak | native_gate_bot_scan.lua | a signal leak to unlock in scan mode | repair missions (the suit's repair laser) |
| 285 | scan_station | native_gate_bot_scan.lua | a station's scan: its modules in view, one after another | fight missions |
| 290 | collect | native_gate_bot_collect.lua | the objective's drop: flown through | (shared order, exclusive) |
| 290 | scan_ship | native_gate_bot_scan.lua | a ship's deep scan: followed and scanned | fight missions |
| 290 | talk_open | native_gate_bot_talk.lua | a person in reach (3 km; 6 km aboard a station), the conversation free: the comm call | the dock rule (it docks at a person's station first) |
| 300 | approach | native_gate_mission_bot.lua | far from the object target (or an escort): the autopilot; after `BOT_APPROACH_MISSES` asks that never began a flight (a target X4 has no path to), the mission's guidance by Shift+A, the two ways in turn | every rule above |
| 350 | mining_asteroid | native_gate_bot_mining.lua | an asteroid target of a mission that is no fight, near: mined | fights |
| 390 | scan_hold | native_gate_bot_scan.lua | a hostile ship or station of an intelligence mission that no scan rule took: hold fire | track's intelligence fly-to |
| 400 | fight | native_gate_mission_bot.lua | a target to fight: closed in on, targeted, the guns | every rule above |
| 500 | scan | native_gate_mission_bot.lua | a ship or station of an intelligence or scan mission: scan mode and the scan's start | the scan rules (280-390) |
| 590 | talk_quiet | native_gate_bot_talk.lua | the lines of a talk the bot did not open: no call into it | the flying and fighting rules |
| 600 | npc | native_gate_mission_bot.lua | a person: the comm talk and the hand-in choice | the talk driver, foot, dock, hand-in, passenger |
| 700 | station | native_gate_mission_bot.lua | a station of a hand-in or transport mission: docked, the wares sold, items given | trade, barter, hand-in |
| 900 | near | native_gate_mission_bot.lua | anything else in reach: wait | every rule above |

The built-ins keep their orders (place 100, undock 200, approach 300, fight 400, scan 500, npc 600, station 700,
near 900; `tests/test_mission_sweep.py` pins them). Two of them are replaced by name in place: `place` by the deploy
file (its wrapper: no launches on a find or fly-to that is no resource find) and `undock` by the dock file (it leaves
only a dock where the objective is not).

## Readers

| Order | Reader | File | What it reads (ctx fields) |
|---:|---|---|---|
| 5 | thread_state | native_gate_bot_thread.lua | the bot's per-mission fields brought back when its own mission is another one than the thread played last |
| 10 | objective | native_gate_bot_objective.lua | `objective_type`, `objective_step`, `objective_steps`, `objective_action_text` |
| 20 | barter | native_gate_bot_barter.lua | `barter_phase`, `barter_steps`, `barter_station`, its distance and dock, `barter_cargo`; `give_skip` for a barter |
| 20 | collect | native_gate_bot_collect.lua | `collect_choice` (the drop), `collect_box` (the objective's lockbox); the loot window (its own state) |
| 20 | crew | native_gate_bot_crew.lua | `crew_request` |
| 20 | dock | native_gate_bot_dock.lua | `dock_docked`, `dock_at`, `dock_target_in`, `dock_aboard`; where the mission began |
| 20 | foot | native_gate_bot_foot.lua | `foot_walking`, `foot_room` |
| 20 | guard | native_gate_bot_guard.lua | `guard_protected` (remembered for the mission) with its `_id` and `_lua`, `guard_present`, `guard_ship_distance`, `guard_target_distance` |
| 20 | guild | native_gate_bot_guild.lua | `guild_info`, `guild_intro`, `guild_faction` |
| 20 | passenger | native_gate_bot_passenger.lua | `passenger_wait` (a known passenger mission's wait) |
| 20 | plot | native_gate_bot_plot.lua | `plot_macro`, `plot_ring`, `plot_finish`, `plot_anomaly` |
| 20 | scan | native_gate_bot_scan.lua | `scan_objective`, `scan_leak`, `scan_unlock_fails`, `scan_leak_distance` |
| 20 | suit | native_gate_bot_suit.lua | `suit_in`, `suit_walking`, `suit_job` |
| 20 | targeting | native_gate_bot_targeting.lua | `targeting_opposing`, `targeting_macro`, `targeting_pick`, `targeting_count`, `targeting_guard` |
| 20 | trade | native_gate_bot_trade.lua | `trade_plan`, `trade_wares`, `trade_names_missing` |
| 20 | tutorial | native_gate_bot_tutorial.lua | `tutorial`, `tutorial_own`, `tutorial_objtype`, `tutorial_hint`, `tutorial_menus`, `tutorial_stale` |
| 30 | hunt | native_gate_bot_hunt.lua | `hunt_prey`, `hunt_wait`, `hunt_hop` (after the targeting reader, whose faction and macro it uses) |
| 30 | motion | native_gate_bot_motion.lua | `motion` (autopilot, speed, place) |
| 30 | talk | native_gate_bot_talk.lua | the conversation (`talk_active`, `talk_cancelling`, `talk_dialog`, `talk_options`, `talk_menu`, `talk_known`), the question (`talk_question`, `talk_question_owner`), who may talk (`talk_may`, `talk_may_answer`, `talk_may_start`, `talk_owner`), `talk_person`, `talk_take`, `talk_aside` |

Readers only read, and write ctx fields named after them (and `ctx.give_skip`); a reader may keep its own
bookkeeping across readings in `ctx.state.<name>_*` (collect's loot window, guard's protected object, hunt's anchor,
dock's start). On a ctx that no reading built (`M.reading(ctx)` false) every reader leaves its fields at their
defaults.

## Shared orders

Rules that share an order are asked by name, so each group below is mutually exclusive by its conditions; a pair
that could hold at once got orders of its own instead.

| Order | Rules | Why they never hold together |
|---:|---|---|
| 80 | build_plot, craft, escape, guild, guild_goal, research | craft: objective type craft; research: type research, or no type and a research the text names; escape: type retreat, or an escape phrase under none of the types it leaves (craft and research among them, talk-to and dock too); build_plot: a sector target whose text ends in a plot size ("Buy plot ... km", no escape phrase); guild: the intro mission the guild reader names (one talk-to objective); guild_goal: only a goal reading without any mission (`ctx.kind` goal, which the module does not make yet), where no objective is read |
| 95 | deploy, handin, mining, plot_race_start, plot_terraforming_project, scan_any, search, track | by objective type and wares: deploy takes deploy, coverage and the resource find (a find with a mineable ware), which mining, search and track leave to it; handin only inventory items (no cargo ware), mining only a mineable cargo ware, search no cargo ware; scan_any type scan, search type find (or its custom search text), never in intelligence or guidance missions, which are track's (find and fly-to there, any objective of a guidance course); the race start only hold_position, lookat and the countdown's wait right after them (set by the time trial alone); the terraforming project only its three types in a terraforming mission |
| 96 | claim_aboard, track_band | objective type claim against objective type track |
| 190 | crew, talk_aboard | crew's target is a station with a crew request, talk_aboard's a person or a ship's pilot |
| 240 | escort, station_fight | escort: a ship that is not hostile, or the anchor of a protect objective; station_fight: a fight objective (destroy, kill, attack, defeat, neutralize, or none or custom with fight words) whose targets are stations or their parts |
| 250 | build_station, dock, targeting | targeting picks only targets of a fight objective, a patrol's ships or a protect step's hostile ones; build_station and dock never take a target to fight; build_station a player-owned empty station of a build mission, dock a person, or a station or capital ship of a dock-at, talk-to or pickup-person objective |
| 270 | plot_race_ring, plot_thefan_finish | the target's macro: a ring of the time trial, or the Fan's finish line (also the one remembered in its own mission while the teleport step shows) |
| 275 | plot_mentor_anomaly, plot_thefan_tide, plot_welfare_anomaly | an anomaly in each plot's own mission: the mentor's custom action text, the Fan's Tide texts, the welfare mission's name |
| 290 | collect, scan_ship, talk_open | the objective's targets: a drop (collect), a ship under a scan objective (scan_ship), a person or a ship's pilot under a talk objective (talk_open) |

## Plan ops of the rule files

Not rules: script ops the sweep's plans call (`X4LAN_MISSION_BOT.op{name, canonical, call}`). A canonical op is in
every client's plan at the same tick and changes the world only through MD; the others are this client's player's
calls, captured as a click is.

| Op | Kind | File | What it does |
|---|---|---|---|
| go | player | native_gate_bot_op_travel.lua | the player goes somewhere without a mission: Plot course and the autopilot |
| guild_look | player | native_gate_bot_guild.lua | reads a guild's station, offers, money and missions (read only) |
| guild_talk | player | native_gate_bot_guild.lua | plays a guild's talk while no rule can (after the intro mission is gone) |
| offer_take | player | native_gate_bot_op_offer_take.lua | takes the offer whose name is a stock text, by its text id |
| md_signal | canonical | native_gate_bot_op_md_signal.lua | signals one whitelisted stock MD cue for a slot's player |
| relation | canonical | native_gate_bot_op_relation.lua | sets a faction's standing with the player under test (a fixture) |
| tutorial_take | canonical | native_gate_bot_op_tutorial_take.lua | starts one of X4's tutorials for the player under test |
| world_target | canonical | native_gate_bot_op_world_target.lua | puts a mission's world target in the condition it needs (a fixture) |

## Owners decided at the merge

- Lockboxes: subtarget_lockbox opens them by their locks (backlog fight_subtargets); collect's stopgap that fired at
  the box is gone. collect keeps the drops (the objective's first, then the loot window after a kill or an opened
  box); the hunt records its prey for that window again (`ctx.state.hunt_prey`).
- Protect, defend, guard steps: the guard (hold_fire) owns its whole situation while the protected object is in the
  sector (`M.guard_owns`, native_gate_bot_guard.lua): the protect steps, the fights next to the protected object near
  or far, and the hunt's prey near it (guard_prey, 89). targeting, subtarget for a ship target, subtarget_standoff and
  the hunt stand aside there by their `when()`, so nothing fires there without the guard's line check; out of the
  guard's reach the approach flies with the guns off. Its order alone did not keep this: the guard's `when()` takes
  only targets in reach, and on 24 November the review's mocked probe of GM_Rescue_Ship had targeting fire at a
  mine 150 m from the stuck ship while the objective's first mine was beyond the fight range. targeting_hold keeps
  defend, guard and escort steps nobody else reads.
- Waits: a passenger mission's waits are passenger's (its menu and talks come during them), the race countdown is
  plot_race_start's, a held tutorial's tutorial_hold's, a fleet delivery's await fleet's; every other wait and await
  the hold's; dock_stay only the on-foot steps at a dock.
- Talking to a person: the dock rule docks for any person aboard a station or a capital ship (dock_rule); docked at
  the person's station the foot rule calls from the seat first and then goes in person, aboard a capital ship
  talk_aboard calls; the talk driver opens calls in reach (talk_open) and plays the dialogs (talk); hand-ins and
  passengers keep their own talks; the built-in npc rule answers what is left. The foot rule goes in person once the
  talk driver's quick calls moved nothing.
- Calls: talk_answer answers target-monitor questions; the missions tutorial's own answer step stands in only
  without the talk driver.
- Finds and places: search the area finds, track the moving guidances and intelligence fly-tos, deploy the deploy
  and coverage objectives and the resource finds; undock_place leaves a dock for every place objective first.
- Targets: station_fight, escort, the guard and the subtarget rules (240-248) before targeting (250), as targeting's
  own header asks; a patrol's ship targets are targeting's group fight. Near a protected object the guard's
  situation decides, not the order (the bullet above).
- Orders moved at the merge. Ties the names used to break: mining_release 5 to 6, tutorial_hint 40 to 41, thread 50
  to 48, ship 60 to 61, undock_place 80 to 82, collect_loot 85 to 86, tutorial_hold 95 to 91, claim 95 to 93,
  passenger 95 to 94, fleet 95 to 97, hold 95 to 98, dock_stay 98 to 99, talk_hold 190 to 191. Owners before
  targeting: guard 290 to 245, the subtarget rules to 246-248. At order 80 a craft or research objective is its own
  rule's by type, and escape leaves both whatever their text says.

## Open items

- subtarget_lockbox opens the objective's first target only: the hand-over to the next box when one has to hold
  fire, which collect's stopgap made, is not carried over.
- Near a protected object the fight is the guard's simpler one: no match speed on a fleeing ship and no per-target
  feedback (targeting's), and a big hull is closed in on rather than held at the stand-off's band. escort (in its
  escort and follow objectives) and station_fight, both asked at 240 before the guard, keep no line check of their
  own.
- No rule is asked while no mission is listed (talk's missionless calls, claim without a mission, guild's goal): the
  module's no-mission path and a goal entry of the `bot` op are still to come.
- A per-tick slot of their own for rules (suit, foot, search, claim and plot still borrow the docking flight's
  `ctx.state.docker`), the cutscene's hold of the docking flight, and a cleanup hook when a mission ends (escort's
  God) are module work not done here.
- Some shared orders rest on what the missions hold rather than on a check of their own: a guidance course has only
  fly-to objectives (track at 95), a plot to buy and a research's name carry no escape phrase (80). A sweep row
  whose action is another group member's than the objective wants is the sign that one of them needs an order of its
  own.
