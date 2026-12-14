# Mission trigger audit, 4 Dec 2026: which player triggers reach players 2..N

One list of every mission-script trigger kind X4 uses that refers to the player, with how often the stock scripts use
it, the mechanism our build uses (or lacks) to deliver it to player k, and what a live run saw for players 1, 2 and 3.
Base: contrib/ferrite-p2-all a372149c0. Tools: `tools/dev/trigger_audit.py` (inventory, MD listeners, table) and the
action test `triggers` (`tools/dev/action_tests.py run triggers`).

## Evidence, and what kind it is

- **Static inventory (game data, read only):** every MD script of the base game and DLCs: 282 trigger kinds, 5,335
  uses in 368 files / 306 scripts (player events, events on player.entity / ship / stored player references, md.Setup
  player groups, implicit conversation/briefing/mission events, LIB_Generic handlers with a player default, polled
  `player.*` conditions, `player.*` filters). Uses are split by who owns the script at runtime in our build (mission
  library / generic missions / start stories = owned by the accepting player; plot and manager scripts = nobody).
- **Live run (the real game):** run 20261204-170506, X4 9.00 (pinned copy), 3 clients on one PC, lockstep, 150 ms
  round trip, players in three far-apart sectors (warped apart twice). Each player took a fixture mission (the
  "owned" tree: listeners started in the owner's frame), and a second, unowned tree of the same listeners started in
  the canonical frame (as a plot/manager script's do). Every player then ran the same scripted actions (accept,
  briefing, set active, boost, travel mode, rest, target/fire, deeds: signal + inventory + money + relation +
  blueprint, conversation, scan mode, satellite launch, stand up / sit down, warp, suit out / home, abort), p2 and p3
  staggered 5 s after p1. The listeners are our test cues, not the stock missions: the run shows whether X4 + gate
  deliver each kind to a listener of player k, not that a given stock mission completes. The TRIG rows were identical
  on all three clients except event_player_discovered_mission_offer (see below); no desync, no gate failure.
- **Not proven by the run:** kinds the scripted actions did not cause are "not reached"; their status comes from the
  mechanism read from our source only.

## Totals (282 kinds; uses outside tutorials/scenarios = 4,119)

| status | owned mission (kinds / uses) | unowned script (kinds / uses) |
|---|---|---|
| works for p1, p2, p3 | 38 / 1,996 | 18 / 1,184 (4 of them forwarded with event.object = P1) |
| BROKEN for p2..N, proven | 1 / 1 | 2 / 214; p1 only: 7 / 141 events and 6 / 321 polls |
| heard for every player but in P1's frame (or the poster's) | - | 6 group kinds / 9 |
| p1 only because p2/p3's action did not happen | 12 / 314 | 9 / 187 |
| inconclusive / client-local | 6 / 27 | 4 / 15 |
| not reached by the test | 184 / 975 | 189 / 1,242 |
| no listener (filters, handler-only rows) | 41 / 806 | 41 / 806 |

## Proven gaps, by mechanism (live, the real game)

1. **B: an unowned step binds "the player" once, to player 1** (1,215 in-scope uses; 735 in unowned scripts).
   - LIB_Generic `ApproachObject_Handler` started unowned: default ApproachObject = player 1's entity for all three
     fixtures; it signalled when player 1 came within 5 km of p2's and p3's ships (rows TRIG_HANDLER tree=global,
     object=P1). Started in an owned mission it used the owner's entity for p1, p2 and p3 (works). 124 uses, 90 in
     unowned scripts (today's gs_terran1 Ch2_2 class).
   - LIB_Generic `LeftSector` started unowned completed when **p3** left the start sector, with object = P1, while P1
     was still there (any player's move completes it). Owned: correct for p1, p2, p3.
   - Polls of `player.sector / zone / ship / room / occupiedship / isinconversation` in an unowned cue read P1 only
     (owned polls: each owner's own values). 861 poll uses.
2. **G forward: shared listeners on player.entity hear p2/p3's moves in their own scope, but event.object is player
   1's entity** (event_object_changed_sector/zone @player.entity, @stored: 132 + 4 + 12 + 6 uses). Scripts that test
   `event.object == player.entity` or use event.object fail for p2..N.
3. **Not forwarded to unowned listeners at all:** event_object_signalled, event_inventory_added/removed on
   player.entity, event_player_relation_changed: owned missions get them for p1..p3, unowned scripts only for p1
   (66 + 17 + 4 + 33 in-scope uses).
4. **Conversation finish runs unowned listeners in player 1's frame:** event_conversation_finished (234 uses, 196 in
   scope) heard for all three players' conversations, every one with player.entity = P1 (started / next_section are
   in the right frame).
5. **Group listeners:** unowned listeners on md.Setup's player groups hear p2/p3's ships but run in P1's frame; four
   rows of *owned* missions (docking_impossible on the PlayerOccupiedShipGroup) ran in the scope of the ship's player,
   not the mission owner's.
6. **event_control_entity_removed @player.entity:** p1 gets it at stand-up; p2/p3 stood up (their stopped_control
   fired) but got none (1 use).
7. **event_player_discovered_mission_offer is client-local:** each client raised it from its own UI at its own time,
   always on player 1, so MD state differs between clients (1 use; a determinism risk, not only a p2 gap).

## Expected broken by mechanism (not reached by the test)

- **F faction notice on player 1** (16 kinds, 59 uses, 26 scripts; story_boron 10, notifications 9, story_split 7,
  story_research_erlking 4, rml_buildstation 3): build_*, built_ship/station, owned_*, trade_completed, bomb_attached.
- **P X4 asks "the universe's player"** (15 kinds, 50 uses, 29 scripts; notifications 10, tutorial_spacesuit 5,
  tutorial_global 4): destroyed @player.entity, activated_weapon(group), collected_ware, opened_crate/lockbox,
  entered_gate, ejected, ship_hit, out_of_ammo, alert/warning.
- **? no mechanism found** (11 kinds, 32 uses, 12 scripts; story_criminal 11): platform triggers, signal leak
  creation, anomaly, recyclables, gravidar factor, lost volatile wares, discovered_mission_offer.
- **U client UI** (event_player_interaction, 23 uses, 14 scripts; story_paranid 6, conversations 4).

## Test gaps to close before the fix list is final

- p2/p3's suit out was refused by the gate ("TransportPlayerToTarget (flight)", once each), so teleport, room /
  object changes, control entity added, activated_weapon and owned_destroyed were seen for p1 only. Worth its own
  look: suit out for players 2..N in flight was refused in this build.
- 184 kinds (975 in-scope uses) were not caused by the actions: signal leaks and data vaults, crates, kills and
  attacks on a real target, research, builds, trades, docking at a station, platform triggers. A second run with
  those actions (split to fit 20 minutes) would turn most "not reached" rows into works / BROKEN.
- changed_target (p2 only), discovered_object and hacked_object (p1 only, not test actions), guidance_enabled
  (p3 only) are inconclusive.

## The table

Columns: uses = all (outside tutorials/scenarios); owned pK = how often player K's own action reached a listener in a
mission player K owns; unowned pK = how often a listener of a script nobody owns heard it in player K's frame ('-'
never, n/a no listener); "-- RUN:" notes are read from the rows by hand.

| kind | family | uses (not tutorial/scenario) | files | scripts (uses) | owned p1 | owned p2 | owned p3 | unowned p1 | unowned p2 | unowned p3 | mechanism | status owned / unowned |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| event_player_signal_unlock_finished | player | 61 (55) | 21 | placedobjects 31, signal_leaks 4, story_split 4, scenario_tutorials 3, story_criminal 2 ... | - | - | - | - | - | - | G scan routine 0x71cf10 in scope + its posts forwarded | not reached / not reached |
| event_player_repaired_signal_leak | player | 46 (43) | 13 | placedobjects 31, signal_leaks 3, story_split 2, rml_repairsignalleaks 1, scenario_advanced 1 ... | - | - | - | - | - | - | G did table: leak repaired 0x651249 | not reached / not reached |
| event_player_teleport_successful | player | 34 (26) | 16 | story_thefan 5, story_split 5, scenario_advanced 4, story_terraforming 4, story_criminal 3 ... | 2 | - | - | 2 | - | - | G pvehk_event_now TeleportSuccessful -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_player_relation_changed | player | 33 (33) | 13 | story_paranid 6, x4ep1_war_subscriptions 5, story_yaki 5, notifications 4, playerreputation 2 ... | 1 | 1 | 1 | 1 | - | - | S faction relation change; posted on the universe's player of the frame that changed it | works / p1 only (not p2,3) |
| event_player_started_control | player | 31 (14) | 18 | scenario_tutorials 8, story_criminal 3, scenario_combat 2, setup 2, scenario_presidents_end 2 ... | 1 | 1 | 1 | 1 | 1 | 1 | G pvehk_event_now ControlStarted at the gate's seat changes | works / any player |
| event_player_changed_activity | player | 27 (21) | 16 | scenario_advanced 4, tutorial_modes 4, story_boron 3, scenario_tutorials 2, tutorial_captureship 2 ... | 4 | 4 | 4 | 4 | 4 | 4 | S activity setter in scope (ui_replay travel/scan/seta) + uirep_activity_tell | works / any player |
| event_player_interaction | player | 24 (23) | 15 | story_paranid 6, conversations 4, notifications 2, genericmissions 1, gmc_assisted_task 1 ... | - | - | - | - | - | - | U raised by the UI (RaisePlayerInteractionEvent) in the probe frame: P_1 | not reached / not reached |
| event_player_changed_target | player | 23 (9) | 14 | scenario_tutorials 5, scenario_advanced 4, scenario_combat 2, tutorial_deploy 2, notifications 1 ... | - | 4 | - | - | 4 | - | S target family in scope; deferred post delivered in scope k + forward -- RUN: target_none/aim_fire picked no target for p1/p3; p2's four came from its own ship; needs a real target pick | p2 only (inconclusive) / p2 only (inconclusive) |
| event_player_stopped_control | player | 22 (11) | 15 | scenario_tutorials 6, scenario_combat 2, scenario_transport_refugees 2, boarding 1, cover 1 ... | 2 | 1 | 1 | 2 | 1 | 1 | G pvehk_event_now ControlStopped | works / any player |
| event_player_bomb_attached | player | 16 (16) | 7 | story_split 6, story_paranid 3, story_boron 2, story_criminal 2, rml_sabotage 1 ... | - | - | - | - | - | - | F posted when the bomb's owner is the player faction: the universe's player | not reached / not reached |
| event_player_build_finished_components | player | 14 (13) | 12 | rml_buildstation 2, story_boron 2, fleet_reconstitution 1, notifications 1, rml_escort_ambiguous 1 ... | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_production_started | player | 13 (13) | 5 | x4ep1_mentor_subscription 7, story_thefan 3, story_research_welfare_1 1, story_research_welfare_2 1, story_timelines_epilogue 1 | - | - | - | - | - | - | G research per faction: on P_k for its faction's research | not reached / not reached |
| event_player_killed_object | player | 12 (9) | 10 | notifications 2, skill_gain 2, gm_killmasstraffic 1, rml_destroy_matching_objects 1, rml_patrol 1 ... | - | - | - | - | - | - | G did table: kill notice 0x3e5563 | not reached / not reached |
| event_player_production_finished | player | 12 (12) | 5 | story_thefan 4, diplomacy 3, x4ep1_mentor_subscription 3, notifications 1, story_research_welfare_2 1 | - | - | - | - | - | - | G research per faction | not reached / not reached |
| event_player_production_cancelled | player | 11 (11) | 2 | x4ep1_mentor_subscription 8, story_thefan 3 | - | - | - | - | - | - | G research per faction | not reached / not reached |
| event_player_opened_crate | player | 10 (9) | 9 | story_paranid 2, gm_bringitems 1, gmc_retrieve_dead_drop 1, notifications 1, x4ep1_mentor_subscription 1 ... | - | - | - | - | - | - | P crate actions refused for every slot (compslot verdicts) | not reached / not reached |
| event_player_research_unlocked | player | 10 (10) | 8 | crisis_xenon_khaak_combo 2, x4ep1_mentor_subscription 2, npc_agent 1, story_research_embassy 1, story_research_xen_equipment 1 ... | - | - | - | - | - | - | G research per faction | not reached / not reached |
| event_player_travelmode_started | player | 10 (3) | 5 | scenario_tutorials 6, notifications 1, scenario_combat 1, gs_terran2 1, story_terraforming 1 | 1 | 1 | 1 | 1 | 1 | 1 | G ptrv: travel routines in scope, posts forwarded (players/slots/pilot_travel.h) | works / any player |
| event_player_attacked_object | player | 9 (4) | 9 | gm_patrol 1, notifications 1, scenario_combat 1, story_diplomacy_intro 1, story_criminal 1 ... | - | - | - | - | - | - | G patk_post on P_k (players/slots/pilot_attack.h) | not reached / not reached |
| event_player_created_signal_leaks | player | 9 (9) | 5 | story_criminal 3, story_paranid 2, story_covert_operations 2, signal_leaks 1, story_split 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_signal_unlock_impossible | player | 9 (8) | 9 | notifications 1, scenario_tutorials 1, signal_leaks 1, story_paranid 1, story_research_welfare_2 1 ... | - | - | - | - | - | - | G scan routine in scope + forwarded | not reached / not reached |
| event_player_activated_platform_trigger | player | 7 (7) | 3 | story_criminal 4, gs_pirate2 2, story_covert_operations 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_activated_weapon | player | 6 (5) | 3 | tutorial_spacesuit 4, notifications 1, scenario_tutorials 1 | 1 | - | - | 1 | - | - | P ship's control entity asked outside scopes (0x44d680); also only at a seat takeover -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_player_blueprint_added | player | 6 (6) | 4 | tutorial_stations_shipyard 3, notifications 1, story_boron 1, story_research_erlking 1 | 2 | 1 | 1 | 2 | 2 | 2 | S the frame's player | works / any player |
| event_player_money_updated | player | 6 (3) | 5 | story_split 2, notifications 1, scenario_trading_1 1, scenario_trading_2 1, scenario_trading_3 1 | 1 | 1 | 1 | 1 | 1 | 1 | S company money; the frame's player | works / any player |
| event_player_signal_unlock_failed | player | 6 (4) | 5 | scenario_tutorials 2, genericmissions 1, notifications 1, signal_leaks 1, tutorial_modes 1 | - | - | - | - | - | - | G scan routine in scope; this post (0x71d90d) is NOT forwarded to shared scripts | not reached / not reached |
| event_player_travelmode_charge_started | player | 6 (2) | 3 | scenario_tutorials 4, notifications 1, story_terraforming 1 | 1 | 1 | 1 | 1 | 1 | 1 | G ptrv | works / any player |
| event_player_activated_weapongroup | player | 5 (1) | 2 | scenario_tutorials 4, gs_pirate2 1 | - | - | - | - | - | - | P weapons path; event itself not handled | not reached / not reached |
| event_player_boost_started | player | 5 (2) | 5 | scenario_advanced 1, scenario_combat 1, scenario_tutorials 1, tutorial_flight 1, story_terraforming 1 | 2 | 2 | 2 | 2 | 2 | 2 | S X4's deferred post on the control entity; due delivery opens scope k (pvehk_deliver_enter) | works / any player |
| event_player_collected_ware | player | 5 (3) | 4 | scenario_tutorials 2, notifications 1, tutorial_global 1, tutorial_mining 1 | - | - | - | - | - | - | P "collect" is one of the control-entity paths | not reached / not reached |
| event_player_discovered_object | player | 5 (1) | 2 | scenario_tutorials 4, rml_scan 1 | 4 | - | - | 4 | - | - | S scan finish 0x735550 in scope (scm); other discoveries unknown -- RUN: radar finds while p1 flew in its start sector; p2/p3's sectors had nothing new | p1 only (inconclusive) / p1 only (inconclusive) |
| event_player_signal_unlock_started | player | 5 (4) | 5 | genericmissions 1, notifications 1, signal_leaks 1, tutorial_modes 1, scenario_transport_refugees_engineer 1 | - | - | - | - | - | - | G scan routine in scope + forwarded | not reached / not reached |
| event_player_trade_completed | player | 5 (3) | 5 | notifications 1, rml_largesupply 1, story_thefan 1, scenario_trading_1 1, scenario_trading_3 1 | - | - | - | - | - | - | F trade family: faction scope, no slot scope | not reached / not reached |
| event_player_travelmode_stopped | player | 5 (1) | 4 | scenario_tutorials 2, scenario_combat 1, gs_terran2 1, scenario_dragonfyre 1 | 1 | 1 | 1 | 1 | 1 | 1 | G ptrv | works / any player |
| event_player_build_added | player | 4 (4) | 3 | story_boron 2, lib_generic 1, story_research_erlking 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_build_finished | player | 4 (3) | 4 | rml_build_object 1, scenario_advanced 1, tutorial_stations_shipyard 1, story_research_erlking 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_build_started | player | 4 (4) | 3 | story_boron 2, rml_build_object 1, story_ventures 1 | - | - | - | - | - | - | F build batches run canonical in the probe frame (no slot scope) | not reached / not reached |
| event_player_collected_ammo | player | 4 (2) | 3 | scenario_tutorials 2, notifications 1, story_yaki 1 | - | - | - | - | - | - | G did table: ammo 0x3cd1b0 | not reached / not reached |
| event_player_entered_anomaly | player | 4 (4) | 3 | story_research_welfare_1 2, x4ep1_mentor_subscription 1, story_criminal 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_hacked_object | player | 4 (4) | 4 | gm_hackpanel 1, rml_hack_object 1, story_criminal 1, story_covert_operations 1 | 75 | - | - | 75 | - | - | S compslot hack in scope k (presentation/ui/menus/ui_compslot.h) -- RUN: 75 at once at 154 s in p1's sector from a stock script; p2/p3 not reached | p1 only (not a test action) / p1 only (not a test action) |
| event_player_owned_collected_resource | player | 4 (0) | 4 | scenario_mining_2 1, scenario_mining_3 1, scenario_mining_4 1, scenario_mining_7 1 | - | - | - | - | - | - | F owned assets: P_1 | not reached / not reached |
| event_player_owned_dropped_objects | player | 4 (0) | 4 | scenario_mining_2 1, scenario_mining_3 1, scenario_mining_4 1, scenario_mining_7 1 | - | - | - | - | - | - | F owned assets: P_1 | not reached / not reached |
| event_player_owned_killed_object | player | 4 (1) | 4 | rml_destroy_rarelyonsight 1, scenario_mining_lib 1, scenario_presidents_end 1, scenario_trading_3 1 | - | - | - | - | - | - | F owned assets: P_1 | not reached / not reached |
| event_player_activated_cockpit_view | player | 3 (0) | 1 | scenario_tutorials 3 | - | - | - | - | - | - | U view events dropped in sessions (determinism/attention/view_events.h) | not reached / not reached |
| event_player_deactivated_platform_trigger | player | 3 (3) | 1 | story_criminal 3 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_ejected | player | 3 (3) | 3 | notifications 1, tutorial_global 1, story_boron 1 | - | - | - | - | - | - | P X4's eject 0x70efd0 runs only for X4's player; slots 2+ get an MD suit | not reached / not reached |
| event_player_licence_added | player | 3 (3) | 2 | notifications 2, tutorial_stations_shipyard 1 | - | - | - | - | - | - | S the frame's player (licence bought by inventory kind 4 in scope) | not reached / not reached |
| event_player_owned_attacked_object | player | 3 (2) | 3 | notifications 1, story_diplomacy_intro 1, scenario_mining_lib 1 | - | - | - | - | - | - | G patk_owner_post: P_k when the attacker is slot k's ship; coop fleet ships: P_1 | not reached / not reached |
| event_player_paid_build_plot_changed | player | 3 (3) | 3 | rml_buildstation 1, rml_claimplot 1, story_boron 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_repaired_object | player | 3 (2) | 3 | rml_repairobject 1, story_thefan 1, scenario_transport_refugees_engineer 1 | - | - | - | - | - | - | G did table: destructible repaired (ctor 0x518158) | not reached / not reached |
| event_player_unlocked_platform_trigger | player | 3 (3) | 2 | story_split 2, gm_prisonbreak 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_assigned_hired_actor | player | 2 (1) | 2 | conversations 1, scenario_tutorials 1 | - | - | - | - | - | - | S the conversation owner's hire click in scope k | not reached / not reached |
| event_player_boost_stopped | player | 2 (1) | 2 | scenario_advanced 1, tutorial_flight 1 | 2 | 2 | 2 | 2 | 2 | 2 | S as boost_started | works / any player |
| event_player_built_ship | player | 2 (2) | 1 | notifications 2 | - | - | - | - | - | - | F wharf build of a player ship: no slot scope | not reached / not reached |
| event_player_built_station | player | 2 (2) | 2 | inituniverse 1, notifications 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_fired_empty_weapon_group | player | 2 (2) | 1 | tutorial_global 2 | - | - | - | - | - | - | P guns fire through leased controllers for every slot | not reached / not reached |
| event_player_owned_attacked | player | 2 (2) | 2 | notifications 1, story_split 1 | - | - | - | - | - | - | F owned victim notice: "Not ported" (players/slots/pilot_attack.h) | not reached / not reached |
| event_player_owned_destroyed | player | 2 (2) | 1 | notifications 2 | 1 | - | - | 1 | - | - | F owned assets: P_1 -- RUN: p1's suit was removed at suit-home (faction notice); p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_player_owned_money_updated | player | 2 (1) | 2 | notifications 1, scenario_tutorials 1 | - | - | - | - | - | - | F owned assets: P_1 | not reached / not reached |
| event_player_ship_hit | player | 2 (2) | 2 | npc_usecases 1, x4ep1_mentor_subscription 1 | - | - | - | - | - | - | P control entity asked outside scopes | not reached / not reached |
| event_player_toggled_cockpit | player | 2 (0) | 1 | scenario_tutorials 2 | - | - | - | - | - | - | U view | not reached / not reached |
| event_player_travelmode_charge_aborted | player | 2 (0) | 2 | scenario_tutorials 1, scenario_dragonfyre 1 | - | - | - | - | - | - | G ptrv | not reached / not reached |
| event_player_activated_external_target_view | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | U view events dropped in sessions | not reached / not reached |
| event_player_activated_external_view | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | U view events dropped in sessions | not reached / not reached |
| event_player_activated_floating_view | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | U view events dropped in sessions | not reached / not reached |
| event_player_alert | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P enemy alert is player 1's (docs/PLAYTEST.md) | not reached / not reached |
| event_player_bomb_defused | player | 1 (0) | 1 | scenario_spacesuit_4 1 | - | - | - | - | - | - | G did table: 0x8468e1 | not reached / not reached |
| event_player_boost_charging_started | player | 1 (1) | 1 | story_terraforming 1 | - | - | - | - | - | - | S as boost_started (not proven) | not reached / not reached |
| event_player_build_cancelled | player | 1 (1) | 1 | story_research_erlking 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_build_plot_changed | player | 1 (1) | 1 | story_boron 1 | - | - | - | - | - | - | F as build_started | not reached / not reached |
| event_player_collect_ware_failed | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P as collected_ware | not reached / not reached |
| event_player_commission_added | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | S the frame's player | not reached / not reached |
| event_player_crafted_ammo | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | S inventory craft (kind 1) in scope | not reached / not reached |
| event_player_cycled_active_weapon_ammo | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | P weapons path; event itself not handled | not reached / not reached |
| event_player_detected_object | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_discount_added | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | S the frame's player | not reached / not reached |
| event_player_discovered_mission_offer | player | 1 (1) | 1 | genericmissions 1 | - | - | - | 4 | - | - | ?  -- RUN: each client raises it from its own UI at its own time, always on player 1: NOT in lockstep (the only rows that differed between clients) | client-local (P1 only) / client-local (P1 only) |
| event_player_ejecting | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P as ejected | not reached / not reached |
| event_player_entered_gate | player | 1 (1) | 1 | story_diplomacy_intro 1 | - | - | - | - | - | - | P posted on X4's player when aboard (players/slots/pilot_transit.h: slot 1 only) | not reached / not reached |
| event_player_gravidar_factor_changed | player | 1 (1) | 1 | story_thefan 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_influence_updated | player | 1 (1) | 1 | diplomacy 1 | - | - | - | - | - | - | S the frame's player | not reached / not reached |
| event_player_launched_missile | player | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | P missiles through an AI shoot controller for every slot | not reached / not reached |
| event_player_lost_volatile_wares | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_opened_lockbox | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P as opened_crate | not reached / not reached |
| event_player_out_of_ammo | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P as fired_empty_weapon_group | not reached / not reached |
| event_player_owned_claimed_object | player | 1 (1) | 1 | story_research_cypher 1 | - | - | - | - | - | - | F claim_ship: only its faction is redirected | not reached / not reached |
| event_player_recyclable_processed | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_recyclable_processing_started | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_towed_recyclable_near_furnace | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | ?  | not reached / not reached |
| event_player_warning | player | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | P as alert | not reached / not reached |
| event_object_changed_sector @player.entity | object | 132 (132) | 35 | story_boron 28, story_yaki 15, story_terraforming 11, story_thefan 9, notifications 6 ... | 1 | 1 | 1 | 1 | 2 | 2 | G pvehk_place: 8 place sites, posted for P_k -- RUN: the unowned listener on player 1's entity heard p2/p3's own moves in their scope, but event.object is player 1's entity | works / any player (event.object = P1) |
| event_object_changed_room @player.entity | object | 118 (80) | 30 | scenario_hub 19, story_boron 17, story_criminal 11, story_paranid 9, story_split 7 ... | 2 | - | - | 2 | - | - | G pvehk_event_raw ChangedRoom (deferred on P_k) -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_object_changed_object @player.entity | object | 75 (70) | 18 | story_boron 19, story_thefan 16, story_criminal 10, story_terraforming 7, lib_generic 5 ... | 2 | - | - | 2 | - | - | G pvehk_event_raw ChangedObject -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_object_signalled @player.entity | object | 72 (66) | 38 | modes 11, cinematiccamera 10, scenario_tutorials 6, orders 4, guidance 3 ... | 25 | 2 | 2 | 25 | - | - | S MD/Lua signals in scope reach P_k; X4's startactivity/stopactivity/activitycharged signals are not sent for slots 2+ | works / p1 only (not p2,3) |
| event_object_destroyed @player.entity | object | 59 (18) | 53 | scenario_spacesuit_1 2, scenario_spacesuit_2 2, scenario_spacesuit_3 2, scenario_spacesuit_4 2, scenario_waveattack_1 2 ... | - | - | - | - | - | - | P P_k is in no child list: a slot's death never kills P_k | not reached / not reached |
| event_inventory_added @player.entity | object | 19 (17) | 12 | story_criminal 5, tutorial_global 3, story_split 2, rml_collect_inventory 1, rml_craft_item 1 ... | 1 | 1 | 1 | 1 | - | - | S P_k has its own inventory, changed in scope | works / p1 only (not p2,3) |
| event_inventory_removed @player.entity | object | 5 (4) | 5 | rml_collect_inventory 1, rml_craft_item 1, rml_deliver_inventory 1, scenario_tutorials 1, story_thefan 1 | 1 | 1 | 1 | 1 | - | - | S as inventory_added | works / p1 only (not p2,3) |
| event_long_range_scan_sent @player.entity | object | 5 (5) | 4 | story_boron 2, tutorial_modes 1, gs_terran1 1, story_yaki 1 | - | - | - | - | - | - | S scl: the send runs in scope | not reached / not reached |
| event_speak_finished @player.computer | object | 5 (5) | 1 | story_diplomacy_intro 5 | n/a | n/a | n/a | n/a | n/a | n/a | G speak timer by game time; the computer of the frame's player | no listener / no listener |
| event_object_changed_assignment @player.entity | object | 4 (0) | 1 | scenario_tutorials 4 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_changed_zone @player.entity | object | 4 (4) | 4 | genericmissions 1, guidance 1, rml_map_space 1, x4ep1_mentor_subscription 1 | 1 | 1 | 2 | 1 | 2 | 3 | G pvehk_place -- RUN: the unowned listener on player 1's entity heard p2/p3's own moves in their scope, but event.object is player 1's entity | works / any player (event.object = P1) |
| event_object_undocked_from @player.ship | object | 3 (1) | 2 | scenario_advanced 2, tutorial_mining 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_attacked @player.ship | object | 2 (2) | 1 | story_paranid 2 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_docked @player.entity | object | 2 (2) | 2 | rml_patrol 1, tutorial_platform 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_dropped_objects @player.station | object | 2 (0) | 1 | scenario_tutorials 2 | n/a | n/a | n/a | n/a | n/a | n/a | O a real object bound in the frame that started the step | no listener / no listener |
| event_object_signalled @player.computer | object | 2 (1) | 2 | notifications 1, scenario_tutorials 1 | n/a | n/a | n/a | n/a | n/a | n/a | O a real object bound in the frame that started the step | no listener / no listener |
| event_object_took_area_damage @player.ship | object | 2 (0) | 1 | scenario_spacesuit_2 2 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_weaponmode_changed @player.ship | object | 2 (1) | 2 | scenario_advanced 1, tutorial_mining 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_resourceprobe_launched @player.sector | object | 2 (1) | 2 | scenario_advanced 1, tutorial_mining 1 | n/a | n/a | n/a | n/a | n/a | n/a | O a real object bound in the frame that started the step | no listener / no listener |
| event_scan_finished @player.ship | object | 2 (1) | 2 | scenario_tutorials 1, story_criminal 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_character_animation_finished @player.entity | object | 1 (1) | 1 | story_diplomacy_intro 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_control_entity_added @player.entity | object | 1 (1) | 1 | setup 1 | 1 | - | - | 1 | - | - | O a real object bound in the frame that started the step -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_control_entity_removed @player.entity | object | 1 (1) | 1 | setup 1 | 2 | - | - | 2 | - | - | O a real object bound in the frame that started the step -- RUN: p1 got it at stand-up (101.8 s) and suit-home; p2/p3 stood up too (their event_player_stopped_control fired) but their entity got no control_entity_removed | BROKEN p2,3 / p1 only (not p2,3) |
| event_entity_transport_finished @player.entity | object | 1 (0) | 1 | scenario_presidents_end 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_god_created_object @player.entity | object | 1 (1) | 1 | rml_locate_object 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_long_range_scan_sent @player.ship | object | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_npc_slots_validated @player.entity | object | 1 (1) | 1 | setup_gamestarts 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_attacked @player.controlled | object | 1 (1) | 1 | story_paranid 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_collected_ware @player.ship | object | 1 (1) | 1 | rml_harvest_resources 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_destroyed @player.ship | object | 1 (0) | 1 | scenario_escort 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_dock_assigned @player.entity | object | 1 (1) | 1 | tutorial_platform 1 | 1 | - | - | 1 | - | - | O a real object bound in the frame that started the step -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_object_dock_assigned @player.occupiedship | object | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_docked @player.ship | object | 1 (1) | 1 | gs_pirate1 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_docking_started @player.entity | object | 1 (1) | 1 | tutorial_platform 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_enemy_found @player.entity | object | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_entered @player.entity | object | 1 (1) | 1 | rml_locate_object 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_object_launched_missile @player.ship | object | 1 (1) | 1 | story_thefan 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_object_miningdrones_armed @player.ship | object | 1 (0) | 1 | scenario_advanced 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_satellite_launched @player.sector | object | 1 (1) | 1 | tutorial_deploy 1 | n/a | n/a | n/a | n/a | n/a | n/a | O a real object bound in the frame that started the step | no listener / no listener |
| event_scan_aborted @player.ship | object | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_scan_started @player.entity | object | 1 (1) | 1 | story_criminal 1 | - | - | - | - | - | - | S scm | not reached / not reached |
| event_scan_started @player.ship | object | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | O the ship object, bound in the frame that started the step | not reached / not reached |
| event_speak_finished @player.entity | object | 1 (1) | 1 | gs_terran2 1 | - | - | - | - | - | - | O a real object bound in the frame that started the step | not reached / not reached |
| event_trade_completed @player.sector | object | 1 (0) | 1 | scenario_trading_2 1 | n/a | n/a | n/a | n/a | n/a | n/a | O a real object bound in the frame that started the step | no listener / no listener |
| event_object_destroyed @stored | stored | 24 (15) | 14 | lib_generic 8, story_paranid 2, story_yaki 2, scenario_transport_refugees 2, story_diplomacy_intro 1 ... | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_conversation_started @stored | stored | 21 (18) | 19 | scenario_hub 3, tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1 ... | 1 | 1 | 1 | 1 | 1 | 1 | B stored when the step started | works / any player |
| event_object_signalled @stored | stored | 19 (19) | 18 | tutorial_map_missions 2, tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1 ... | 25 | 2 | 2 | 25 | - | - | B stored when the step started | works / p1 only (not p2,3) |
| event_conversation_finished @stored | stored | 18 (18) | 18 | tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1, tutorial_flight 1 ... | 1 | 1 | 1 | 3 | - | - | B stored when the step started -- RUN: the unowned listener heard all three conversation ends, every one in player 1's frame (player.entity = P1) | works / BROKEN p2,3 (P1 frame) |
| event_conversation_next_section @stored | stored | 18 (18) | 18 | tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1, tutorial_flight 1 ... | 1 | 1 | 1 | 1 | 1 | 1 | B stored when the step started | works / any player |
| event_object_docked @stored | stored | 15 (5) | 6 | scenario_transport_refugees 7, story_thefan 2, story_yaki 2, scenario_transport_refugees_engineer 2, scenario_tutorials 1 ... | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_changed_sector @stored | stored | 12 (9) | 4 | lib_generic 7, scenario_tutorials 3, story_thefan 1, story_yaki 1 | 1 | 1 | 1 | 1 | 2 | 2 | B stored when the step started -- RUN: the unowned listener on player 1's entity heard p2/p3's own moves in their scope, but event.object is player 1's entity | works / any player (event.object = P1) |
| event_object_changed_zone @stored | stored | 6 (0) | 1 | scenario_tutorials 6 | 1 | 1 | 2 | 1 | 2 | 3 | B stored when the step started -- RUN: the unowned listener on player 1's entity heard p2/p3's own moves in their scope, but event.object is player 1's entity | works / any player (event.object = P1) |
| event_object_undocked @stored | stored | 6 (0) | 3 | scenario_transport_refugees 3, scenario_transport_refugees_engineer 2, scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_gravidar_has_scanned @stored | stored | 5 (0) | 3 | scenario_seek_and_destroy 2, scenario_transport_refugees 2, scenario_transport_refugees_escort 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_docking_started @stored | stored | 5 (0) | 2 | scenario_transport_refugees 3, scenario_transport_refugees_engineer 2 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_hull_damaged @stored | stored | 5 (0) | 5 | scenario_tutorials 1, scenario_disable_capship 1, scenario_khaak_boss_battle 1, scenario_m0_boss_battle 1, scenario_weaken_station 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_speak_finished @stored | stored | 5 (5) | 1 | gs_boso 5 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_launched_satellite @stored | stored | 4 (0) | 3 | scenario_tutorials 2, scenario_seek_and_destroy 1, scenario_transport_refugees_escort 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_attacked @stored | stored | 3 (2) | 3 | lib_generic 1, story_covert_operations 1, scenario_transport_refugees 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_launched_lasertower @stored | stored | 3 (0) | 3 | scenario_tutorials 1, scenario_seek_and_destroy 1, scenario_transport_refugees_escort 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_launched_mine @stored | stored | 3 (0) | 3 | scenario_tutorials 1, scenario_seek_and_destroy 1, scenario_transport_refugees_escort 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_undocking_started @stored | stored | 3 (0) | 2 | scenario_transport_refugees 2, scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_changed_room @stored | stored | 2 (1) | 2 | gs_pirate2 1, scenario_transport_refugees 1 | 2 | - | - | 2 | - | - | B stored when the step started -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_object_dock_assigned @stored | stored | 2 (0) | 2 | scenario_tutorials 1, scenario_transport_refugees 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_lock_initiated @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_npc_slots_validated @stored | stored | 1 (0) | 1 | scenario_transport_refugees_engineer 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_attacked_object @stored | stored | 1 (1) | 1 | story_yaki 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_changed_object @stored | stored | 1 (1) | 1 | story_yaki 1 | 2 | - | - | 2 | - | - | B stored when the step started -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only; p2,3 not reached |
| event_object_changed_owner @stored | stored | 1 (1) | 1 | story_yaki 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_changed_true_owner @stored | stored | 1 (1) | 1 | story_yaki 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_collided @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_dock_unassigned @stored | stored | 1 (0) | 1 | scenario_transport_refugees 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_dropped_objects @stored | stored | 1 (1) | 1 | story_diplomacy_intro 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_incoming_missile @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_interiors_despawning @stored | stored | 1 (1) | 1 | lib_generic 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_killed_object @stored | stored | 1 (0) | 1 | scenario_weaken_fleet 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_launched_resourceprobe @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_weapon_ammo_changed @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_weaponmode_changed @stored | stored | 1 (0) | 1 | scenario_tutorials 1 | - | - | - | - | - | - | B stored when the step started | not reached / not reached |
| event_object_docked @PlayerContainerGroup | group | 8 (8) | 3 | story_boron 6, gm_transport_passengers 1, notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked @PlayerContainerGroup | group | 7 (1) | 5 | scenario_khaak_boss_battle 2, scenario_mining_4 2, story_boron 1, scenario_mining_2 1, scenario_trading_3 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_hull_damaged @PlayerControlledGroup | group | 5 (0) | 5 | scenario_khaak_boss_battle 1, scenario_spacesuit_1 1, scenario_spacesuit_2 1, scenario_spacesuit_3 1, scenario_spacesuit_4 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_undocked @PlayerOccupiedShipGroup | group | 5 (2) | 4 | notifications 2, scenario_mining_2 1, scenario_mining_5 1, scenario_mining_lib 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docked @PlayerOccupiedShipGroup | group | 4 (3) | 3 | notifications 2, story_thefan 1, scenario_mining_2 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_undocked @PlayerContainerGroup | group | 4 (4) | 3 | story_boron 2, setup_dlc_pirate 1, story_yaki 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_attack_started @PlayerOccupiedShipGroup | group | 3 (1) | 3 | lib_generic 1, scenario_assassinate 1, scenario_m0_boss_battle 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_gravidar_has_scanned @PlayerContainerGroup | group | 3 (0) | 3 | scenario_mining_5 1, scenario_mining_7 1, scenario_transport_refugees 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_collided @PlayerControlledGroup | group | 3 (0) | 3 | scenario_spacesuit_1 1, scenario_spacesuit_3 1, scenario_spacesuit_4 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docked @PlayerShipsGroup | group | 3 (3) | 3 | lib_generic 1, setup 1, story_boron 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_hull_damaged @PlayerContainerGroup | group | 3 (3) | 3 | lib_generic 1, notifications 1, gs_pirate1 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_incoming_missile @PlayerOccupiedShipGroup | group | 3 (2) | 2 | tutorial_global 2, scenario_weaken_fleet 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_killed_object @PlayerOccupiedShipGroup | group | 3 (2) | 2 | setup 2, scenario_m0_boss_battle 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_killed_object @PlayerShipsGroup | group | 3 (2) | 2 | tutorial_mining 2, scenario_advanced 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_signalled @PlayerShipsGroup | group | 3 (3) | 1 | story_criminal 3 | 2 | 2 | 2 | 4 | - | - | O md.Setup's groups hold every player's objects -- RUN: unowned group listeners hear p2/p3's ships too, but the frame is player 1's (player.* = P1) | works / every ship, P1 frame |
| event_object_undocked @PlayerControlledGroup | group | 3 (2) | 3 | tutorial_global 1, story_boron 1, scenario_transport_refugees 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_scan_finished @PlayerControlledGroup | group | 3 (3) | 3 | gm_patrol 1, rml_scan 1, story_criminal 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_long_range_scan_sent @PlayerContainerGroup | group | 2 (2) | 1 | story_terraforming 2 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked @PlayerOccupiedShipGroup | group | 2 (2) | 2 | cover 1, npc_usecases 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked @PlayerShipsGroup | group | 2 (2) | 1 | npc_usecases 2 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked_object @PlayerContainerGroup | group | 2 (2) | 2 | lib_generic 1, story_criminal 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked_object @PlayerOccupiedShipGroup | group | 2 (1) | 2 | cover 1, scenario_assassinate 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docked @PlayerControlledGroup | group | 2 (2) | 2 | gm_unlockshadyguy 1, orders 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_denied @PlayerOccupiedShipGroup | group | 2 (2) | 2 | notifications 1, story_covert_operations 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_impossible @PlayerOccupiedShipGroup | group | 2 (2) | 2 | notifications 1, story_covert_operations 1 | 2 | 2 | 2 | - | 1 | 1 | O md.Setup's groups hold every player's objects -- RUN: group listeners hear every player's ships; 4 rows of missions owned by p1/p3 and p1/p2 ran in the scope of the player whose ship it was, not the owner's | works, 4 rows in another player's scope / p2,3 own frame |
| event_object_docking_started @PlayerContainerGroup | group | 2 (0) | 2 | scenario_mining_1 1, scenario_mining_5 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_hull_damaged @PlayerOccupiedShipGroup | group | 2 (0) | 2 | scenario_assassinate 1, scenario_m0_boss_battle 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_shield_damaged @PlayerShipsGroup | group | 2 (1) | 2 | npc_usecases 1, scenario_tutorials 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_attack_started @PlayerContainerGroup | group | 1 (0) | 1 | scenario_khaak_boss_battle 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_boost_started @PlayerOccupiedShipGroup | group | 1 (1) | 1 | story_thefan 1 | 4 | 4 | 4 | 4 | - | - | O md.Setup's groups hold every player's objects -- RUN: unowned group listeners hear p2/p3's ships too, but the frame is player 1's (player.* = P1) | works / every ship, P1 frame |
| event_gravidar_has_scanned @PlayerControlledGroup | group | 1 (1) | 1 | skill_gain 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_gravidar_has_scanned @PlayerOccupiedShipGroup | group | 1 (0) | 1 | scenario_mining_2 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_attacked @PlayerControlledGroup | group | 1 (1) | 1 | x4ep1_mentor_subscription 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_changed_owner @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_changed_sector @PlayerContainerGroup | group | 1 (1) | 1 | story_criminal 1 | 3 | 3 | 3 | 4 | - | - | O md.Setup's groups hold every player's objects -- RUN: unowned group listeners hear p2/p3's ships too, but the frame is player 1's (player.* = P1) | works / every ship, P1 frame |
| event_object_changed_zone @PlayerContainerGroup | group | 1 (1) | 1 | encounters 1 | 4 | 4 | 4 | 4 | - | - | O md.Setup's groups hold every player's objects -- RUN: unowned group listeners hear p2/p3's ships too, but the frame is player 1's (player.* = P1) | works / every ship, P1 frame |
| event_object_collected_ware @PlayerContainerGroup | group | 1 (1) | 1 | story_criminal 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_collected_ware @PlayerControlledGroup | group | 1 (1) | 1 | story_criminal 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_collided @PlayerContainerGroup | group | 1 (0) | 1 | scenario_khaak_boss_battle 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_destroyed @PlayerShipsGroup | group | 1 (1) | 1 | setup 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_dock_assigned @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | 1 | 1 | 1 | 1 | - | - | O md.Setup's groups hold every player's objects -- RUN: unowned group listeners hear p2/p3's ships too, but the frame is player 1's (player.* = P1) | works / every ship, P1 frame |
| event_object_dock_too_far @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_dock_unassigned_from @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_aborted @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_denied @PlayerContainerGroup | group | 1 (1) | 1 | story_split 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_denied @PlayerControlledGroup | group | 1 (1) | 1 | story_terraforming 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_impossible @PlayerContainerGroup | group | 1 (1) | 1 | story_split 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_docking_queued @PlayerOccupiedShipGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_dropped_objects @PlayerOccupiedShipGroup | group | 1 (1) | 1 | rml_drop_objects 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_hull_below_function_threshold @PlayerContainerGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_hull_repaired @PlayerContainerGroup | group | 1 (1) | 1 | lib_generic 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_incoming_missile @PlayerContainerGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_signalled @PlayerOccupiedShipGroup | group | 1 (1) | 1 | cover 1 | - | - | - | 2 | - | - | O md.Setup's groups hold every player's objects | not reached / p1 only (not p2,3) |
| event_object_took_area_damage @PlayerControlledGroup | group | 1 (1) | 1 | notifications 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_object_undocked @PlayerShipsGroup | group | 1 (1) | 1 | setup 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_scan_finished @PlayerContainerGroup | group | 1 (1) | 1 | story_paranid 1 | - | - | - | - | - | - | O md.Setup's groups hold every player's objects | not reached / not reached |
| event_conversation_next_section | implicit | 639 (498) | 64 | scenario_hub 124, story_criminal 80, story_paranid 60, story_terraforming 45, story_yaki 45 ... | 1 | 1 | 1 | 1 | 1 | 1 | G conversation slots: the 4 conversation events in the owner's scope, one conversation at a time | works / any player |
| event_ui_triggered | implicit | 602 (326) | 38 | scenario_tutorials 221, scenario_advanced 45, tutorial_stations_shipyard 33, tutorial_stations_building 32, tutorial_map_advanced 25 ... | n/a | n/a | n/a | n/a | n/a | n/a | S raised by the acting player's UI or conversation in its scope | no listener / no listener |
| event_conversation_started | implicit | 529 (441) | 71 | scenario_hub 71, story_criminal 55, story_thefan 55, story_boron 52, story_paranid 35 ... | 1 | 1 | 1 | 1 | 1 | 1 | G conversation slots: the 4 conversation events in the owner's scope, one conversation at a time | works / any player |
| event_conversation_finished | implicit | 234 (196) | 34 | scenario_hub 31, story_paranid 27, story_criminal 26, story_thefan 24, story_boron 18 ... | 1 | 1 | 1 | 3 | - | - | G conversation slots: the 4 conversation events in the owner's scope, one conversation at a time -- RUN: the unowned listener heard all three conversation ends, every one in player 1's frame (player.entity = P1) | works / BROKEN p2,3 (P1 frame) |
| event_mission_aborted | implicit | 108 (106) | 74 | terraforming 9, mc_management 7, x4ep1_war_subscriptions 5, gm_patrol 3, gm_transport_passengers 3 ... | 1 | 1 | 1 | - | - | - | S raised by the acting player's UI or conversation in its scope | works / not reached |
| event_briefing_cancelled | implicit | 80 (73) | 62 | story_diplomacy_intro 10, story_boron 9, story_covert_operations 2, genericmissions 1, gm_achievecoverage 1 ... | 1 | 1 | 1 | - | - | - | S raised by the acting player's UI or conversation in its scope | works / not reached |
| event_briefing_started | implicit | 80 (73) | 62 | story_diplomacy_intro 10, story_boron 9, story_covert_operations 2, genericmissions 1, gm_achievecoverage 1 ... | 1 | 1 | 1 | - | - | - | S raised by the acting player's UI or conversation in its scope | works / not reached |
| event_briefing_submission_selected | implicit | 76 (70) | 58 | story_diplomacy_intro 10, story_boron 9, story_covert_operations 2, gm_achievecoverage 1, gm_ambush 1 ... | - | - | - | - | - | - | S raised by the acting player's UI or conversation in its scope | not reached / not reached |
| event_briefing_submission_unselected | implicit | 76 (70) | 58 | story_diplomacy_intro 10, story_boron 9, story_covert_operations 2, gm_achievecoverage 1, gm_ambush 1 ... | - | - | - | - | - | - | S raised by the acting player's UI or conversation in its scope | not reached / not reached |
| event_conversation_returned_to_section | implicit | 58 (55) | 33 | x4ep1_war_subscriptions 5, story_covert_operations 4, story_yaki 4, gmc_improve_station_defences 3, npc_itemtrader 3 ... | - | - | - | - | - | - | G conversation slots: the 4 conversation events in the owner's scope, one conversation at a time | not reached / not reached |
| event_guidance_enabled | implicit | 12 (8) | 5 | scenario_tutorials 4, story_boron 4, story_unbihexium 2, rml_buildstation 1, x4ep1_mentor_subscription 1 | - | - | 1 | - | - | - | S raised by the acting player's UI or conversation in its scope -- RUN: mis_active changed nothing for p1/p2 (already guided); p3's came at 210 s, cause not identified | p3 only (inconclusive) / not reached |
| event_guidance_disabled | implicit | 4 (4) | 4 | guidance 1, rml_buildstation 1, story_boron 1, story_unbihexium 1 | 1 | 1 | 1 | - | - | - | S raised by the acting player's UI or conversation in its scope | works / not reached |
| event_briefing_interact_button_clicked | implicit | 3 (3) | 3 | rml_buildstation 1, rml_deliver_fleet 1, rml_rescueship_2 1 | - | - | - | - | - | - | S raised by the acting player's UI or conversation in its scope | not reached / not reached |
| event_autopilot_target_set | implicit | 2 (1) | 2 | notifications 1, scenario_tutorials 1 | n/a | n/a | n/a | n/a | n/a | n/a | S raised by the acting player's UI or conversation in its scope | no listener / no listener |
| event_offer_accepted | implicit | 2 (2) | 2 | genericmissions 1, story_thefan 1 | n/a | n/a | n/a | n/a | n/a | n/a | S raised by the acting player's UI or conversation in its scope | no listener / no listener |
| event_autopilot_deactivated | implicit | 1 (1) | 1 | notifications 1 | n/a | n/a | n/a | n/a | n/a | n/a | S raised by the acting player's UI or conversation in its scope | no listener / no listener |
| handler ApproachObject_Handler.ApproachObject | handler | 124 (121) | 21 | story_yaki 22, story_paranid 20, story_terraforming 14, story_unbihexium 11, story_boron 9 ... | n/a | n/a | n/a | n/a | n/a | n/a | B library default player.entity taken when the step starts | no listener / no listener |
| handler ApproachLocation_Handler.ApproachObject | handler | 20 (20) | 6 | story_yaki 9, gs_terran2 5, story_paranid 2, story_unbihexium 2, gs_terran1 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B library default player.entity taken when the step starts | no listener / no listener |
| handler ReachedSector.TargetObject | handler | 6 (6) | 4 | story_split 2, story_covert_operations 2, story_paranid 1, story_terraforming 1 | n/a | n/a | n/a | n/a | n/a | n/a | B library default player.entity taken when the step starts | no listener / no listener |
| handler LeftSector.TargetObject | handler | 3 (3) | 2 | story_terraforming 2, story_split 1 | n/a | n/a | n/a | n/a | n/a | n/a | B library default player.entity taken when the step starts | no listener / no listener |
| handler ReachedSameSector.TargetObject2 | handler | 1 (1) | 1 | story_split 1 | n/a | n/a | n/a | n/a | n/a | n/a | B library default player.entity taken when the step starts | no listener / no listener |
| poll player.entity | poll | 332 (275) | 64 | story_criminal 38, x4ep1_mentor_subscription 24, story_diplomacy_intro 22, story_paranid 20, story_thefan 19 ... | - | - | - | - | - | - | B read in the frame of the cue's owner | not reached / not reached |
| poll player.sector | poll | 153 (143) | 34 | x4ep1_mentor_subscription 22, story_criminal 15, story_terraforming 15, story_diplomacy_intro 14, story_boron 9 ... | changed | changed | changed | changed | - | - | B read in the frame of the cue's owner | works / p1 only |
| poll player.ship | poll | 146 (96) | 36 | tutorial_flight 13, scenario_khaak_boss_battle 12, story_boron 9, story_thefan 9, scenario_advanced 8 ... | changed | - | - | changed | - | - | B read in the frame of the cue's owner -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only (unowned polls read P1) |
| poll player.isinconversation | poll | 49 (48) | 23 | story_boron 14, story_thefan 6, story_diplomacy_intro 5, rml_barterwares 3, story_covert_operations 2 ... | changed | changed | changed | changed | - | - | B read in the frame of the cue's owner | works / p1 only |
| poll @stored | poll | 36 (14) | 13 | scenario_tutorials 16, lib_generic 4, story_paranid 3, story_yaki 2, scenario_presidents_end 2 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.room | poll | 30 (20) | 12 | story_diplomacy_intro 5, story_thefan 5, scenario_hub 5, story_criminal 3, scenario_presidents_end 3 ... | changed | - | - | changed | - | - | B read in the frame of the cue's owner -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only (unowned polls read P1) |
| poll player.controlled | poll | 25 (22) | 13 | gs_pirate2 5, story_buccaneers 3, story_criminal 3, x4ep1_mentor_subscription 2, story_boron 2 ... | - | - | - | - | - | - | B read in the frame of the cue's owner | not reached / not reached |
| poll player.occupiedship | poll | 25 (11) | 10 | scenario_advanced 8, scenario_tutorials 5, tutorial_flight 3, tutorial_deploy 2, tutorial_modes 2 ... | changed | - | - | changed | - | - | B read in the frame of the cue's owner -- RUN: p2/p3's suit-out was refused by the gate (TransportPlayerToTarget in flight), so only p1 left its ship | p1 only; p2,3 not reached / p1 only (unowned polls read P1) |
| poll player.computer | poll | 19 (19) | 19 | npc_usecases 1, tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.station | poll | 11 (11) | 7 | x4ep1_mentor_subscription 5, npc_factionrepresentative 1, story_diplomacy_intro 1, tutorial_flight 1, setup_dlc_pirate 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.activity | poll | 10 (9) | 5 | story_boron 4, tutorial_boarding 2, story_criminal 2, tutorial_modes 1, scenario_mining_2 1 | - | - | - | - | - | - | B read in the frame of the cue's owner | not reached / not reached |
| poll player.target | poll | 6 (4) | 5 | scenario_tutorials 2, story_diplomacy_intro 1, tutorial_flight 1, story_research_welfare_2 1, story_terraforming 1 | - | changed | - | - | - | - | B read in the frame of the cue's owner -- RUN: no real target pick in the test (see event_player_changed_target) | p2 only (inconclusive) / not reached |
| poll player.spacesuit | poll | 5 (4) | 5 | story_paranid 1, x4ep1_mentor_subscription 1, gs_terran1 1, story_hq_discovery 1, scenario_spacesuit_4 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.container | poll | 4 (4) | 3 | story_thefan 2, rml_patrol 1, story_paranid 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.flightassist | poll | 4 (0) | 1 | scenario_tutorials 4 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.zone | poll | 3 (3) | 2 | rml_trackship 2, rml_flyto 1 | changed | changed | changed | changed | - | - | B read in the frame of the cue's owner | works / p1 only |
| poll player.conversationactor | poll | 2 (2) | 1 | npc_state_machines 2 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| poll player.isdockuiactive | poll | 1 (0) | 1 | scenario_tutorials 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the frame of the cue's owner | no listener / no listener |
| filter player.entity | filter | 103 (86) | 35 | story_paranid 22, npc_instantiation 9, scenario_tutorials 6, story_boron 6, story_split 6 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.ship | filter | 100 (76) | 28 | showcases 17, scenario_tutorials 12, story_criminal 12, story_terraforming 8, story_paranid 5 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter @stored | filter | 31 (7) | 11 | scenario_transport_refugees 14, scenario_transport_refugees_engineer 4, story_yaki 3, lib_generic 2, scenario_tutorials 2 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.controlled | filter | 29 (24) | 15 | story_split 6, story_terraforming 4, story_thefan 3, notifications 2, scenario_advanced 2 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.sector | filter | 19 (19) | 13 | story_yaki 4, story_boron 3, genericmissions 2, encounters 1, notifications 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.room | filter | 12 (12) | 10 | story_diplomacy_intro 2, x4ep1_mentor_subscription 2, npc_state_machines 1, npc_usecases 1, showcases 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.occupiedship | filter | 11 (8) | 6 | notifications 5, scenario_transport_refugees 2, skill_gain 1, story_boron 1, scenario_disable_capship 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.isinconversation | filter | 10 (10) | 9 | story_criminal 2, gmc_assisted_task 1, rml_buildstation 1, rml_deliver_fleet 1, tutorial_stations_shipyard 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.station | filter | 8 (5) | 6 | setup_dlc_pirate 2, scenario_hub 2, story_boron 1, story_hyperion 1, story_unbihexium 1 ... | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.container | filter | 5 (5) | 3 | npc_instantiation 2, story_criminal 2, setup 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.platform | filter | 4 (2) | 2 | notifications 2, scenario_waveattack_antigone 2 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.target | filter | 4 (1) | 2 | scenario_tutorials 3, playerreputation 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.cluster | filter | 3 (3) | 1 | setup_dlc_pirate 3 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.conversationactor | filter | 2 (2) | 1 | tutorial_platform 2 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.activity | filter | 1 (1) | 1 | gs_terran2 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.computer | filter | 1 (0) | 1 | scenario_seek_and_destroy 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.timewarp | filter | 1 (1) | 1 | notifications 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |
| filter player.zone | filter | 1 (1) | 1 | gm_transport_passengers 1 | n/a | n/a | n/a | n/a | n/a | n/a | B read in the listener's frame | no listener / no listener |

Mechanism groups:
- **S scoped call**: X4's own code that posts the event runs inside slot k's scope (a replayed UI/flight call, an MD action of a frame slot k owns): X4 posts it on P_k itself
- **G gate post**: the gate posts or re-dispatches the event on P_k inside scope k (pvehk_event_now/raw, the did table, the place sites, patk, ptrv, scan posts, research per faction, conversation slots)
- **O real object**: the source is a real object (a ship, a group of every player's objects, an actor): X4 posts on it whoever acts; the binding decides whose (bound in the owner's frame: its own)
- **P X4 asks 'the universe's player'**: X4's code decides 'did the player do it' outside any scope (the ship's control entity, X4's player only), or runs only for X4's player: P_k never gets it
- **F faction notice on player 1**: a company/faction-level notice X4 posts on the universe's player of a frame that has no slot scope (build, trade, owned assets): player 1's listeners only
- **U client UI / presentation**: raised by one client's UI or view (interaction, view events): by design local or refused
- **B stored binding**: a reference or default taken when the step starts (handler default, stored variable, poll, filter): correct when the step starts in the owner's frame, player 1 forever otherwise
- **? none found**: no mechanism in our source; whether X4 posts it on P_k is not known

What players 2..N do not get, by mechanism, and the scripts that use it:
- **U client UI / presentation**: kinds event_player_interaction (mechanism); scripts story_paranid 6, conversations 4, notifications 2, genericmissions 1, gmc_assisted_task 1, rml_barterwares 1, rml_buildstation 1, rml_deliver_fleet 1, tutorial_map_missions 1, x4ep1_mentor_subscription 1, story_hyperion 1, story_split 1, story_covert_operations 1, story_terraforming 1
- **F faction notice on player 1**: kinds event_player_bomb_attached (mechanism), event_player_build_added (mechanism), event_player_build_cancelled (mechanism), event_player_build_finished (mechanism), event_player_build_finished_components (mechanism), event_player_build_plot_changed (mechanism), event_player_build_started (mechanism), event_player_built_ship (mechanism), event_player_built_station (mechanism), event_player_owned_attacked (mechanism), event_player_owned_claimed_object (mechanism), event_player_owned_killed_object (mechanism), event_player_owned_money_updated (mechanism), event_player_paid_build_plot_changed (mechanism), event_player_trade_completed (mechanism); scripts story_boron 10, notifications 7, story_split 7, story_research_erlking 4, rml_buildstation 3, story_paranid 3, rml_build_object 2, story_ventures 2, story_criminal 2, fleet_reconstitution 1, inituniverse 1, lib_generic 1, rml_claimplot 1, rml_destroy_rarelyonsight 1, rml_escort_ambiguous 1, rml_largesupply 1, rml_sabotage 1, setup 1, story_diplomacy_intro 1, terraforming 1, tutorial_stations_shipyard 1, upkeep 1, story_research_cypher 1, story_research_welfare_2 1, story_thefan 1, story_covert_operations 1
- **P X4 asks 'the universe's player'**: kinds event_object_destroyed @player.entity (mechanism), event_player_activated_weapongroup (mechanism), event_player_alert (mechanism), event_player_collect_ware_failed (mechanism), event_player_collected_ware (mechanism), event_player_ejected (mechanism), event_player_ejecting (mechanism), event_player_entered_gate (mechanism), event_player_fired_empty_weapon_group (mechanism), event_player_opened_crate (mechanism), event_player_opened_lockbox (mechanism), event_player_out_of_ammo (mechanism), event_player_ship_hit (mechanism), event_player_warning (mechanism); scripts notifications 9, tutorial_global 4, story_paranid 2, tutorial_mining 2, x4ep1_mentor_subscription 2, story_boron 2, gs_pirate2 2, gm_bringitems 1, gmc_retrieve_dead_drop 1, npc_usecases 1, story_diplomacy_intro 1, tutorial_boarding 1, tutorial_captureship 1, tutorial_crew 1, tutorial_deploy 1, tutorial_flight 1, tutorial_inputdev 1, tutorial_map 1, tutorial_map_advanced 1, tutorial_map_missions 1, tutorial_map_trading 1, tutorial_modes 1, tutorial_platform 1, tutorial_resupply 1, tutorial_spacesuit 1, tutorial_stations_building 1, tutorial_stations_operations 1, tutorial_stations_shipyard 1, story_split 1
- **? none found**: kinds event_player_activated_platform_trigger (mechanism), event_player_created_signal_leaks (mechanism), event_player_deactivated_platform_trigger (mechanism), event_player_entered_anomaly (mechanism), event_player_gravidar_factor_changed (mechanism), event_player_lost_volatile_wares (mechanism), event_player_recyclable_processed (mechanism), event_player_recyclable_processing_started (mechanism), event_player_towed_recyclable_near_furnace (mechanism), event_player_unlocked_platform_trigger (mechanism); scripts story_criminal 11, notifications 4, story_split 3, story_covert_operations 3, story_paranid 2, story_research_welfare_1 2, gs_pirate2 2, gm_prisonbreak 1, signal_leaks 1, x4ep1_mentor_subscription 1, story_thefan 1
- **O real object**: kinds event_control_entity_removed @player.entity (live); scripts setup 1

Handler rows:
- `TRIG_HANDLER tree=global lib=ApproachObject_Handler owner=none player=0x6c72a object=0x6c72a target=0x6c725 sector=0x6a5ae time=10.4497`
- `TRIG_HANDLER tree=global lib=ApproachObject_Handler owner=none player=0x6c72a object=0x6c72a target=0x22bce sector=0x6a5ae time=10.783`
- `TRIG_HANDLER tree=global lib=ApproachObject_Handler owner=none player=0x6c72a object=0x6c72a target=0x8c66e sector=0x6a5ae time=11.1163`
- `TRIG_HANDLER tree=global lib=LeftSector owner=0x6c72a player=0x16173e object=0x6c72a left=0x6a5ae p=0x6a5ae sector=0x8d616 time=13.483`
- `TRIG_HANDLER tree=owned lib=ApproachObject_Handler owner=0x6c72a player=0x6c72a object=0x6c72a target=0x6c725 sector=0x6a5ae time=24.083`
- `TRIG_HANDLER tree=owned lib=ApproachObject_Handler owner=0x16173c player=0x16173c object=0x16173c target=0x22bce sector=0x46289 time=29.083`
- `TRIG_HANDLER tree=owned lib=ApproachObject_Handler owner=0x16173e player=0x16173e object=0x16173e target=0x8c66e sector=0x8d616 time=34.083`
- `TRIG_HANDLER tree=owned lib=LeftSector owner=0x16173e player=0x16173e object=0x16173e left=0x8d616 p=0x8d616 sector=0x46289 time=132.683`
- `TRIG_HANDLER tree=owned lib=LeftSector owner=0x16173c player=0x16173c object=0x16173c left=0x46289 p=0x46289 sector=0x8c66b time=132.683`
- `TRIG_HANDLER tree=owned lib=LeftSector owner=0x6c72a player=0x6c72a object=0x6c72a left=0x6a5ae p=0x6a5ae sector=0x3863c time=132.683`
