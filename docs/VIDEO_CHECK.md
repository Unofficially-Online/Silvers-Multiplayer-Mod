# Video check: an X4 9.0 empire run, action by action

A published X4 9.0 play-through (an empire built over ten game hours, 18 minutes of video) lists what a person does in
a long game. Each distinct action and menu flow was taken from it with its time in the video, mapped to the action tests
(tools/dev/action_tests.py) and run live with player 2 doing the action (player 3 or player 1 for a spot check), the
other players far away in other clusters, 150 ms round trip, and the clients in sync to the end; the checks read every
client's own answers (no window pictures were taken on the second test PC). Only the actions and the results are kept
here.

Status words: **proven** (a live run with player 2 acting, in sync to the end, the scenario's checks passed),
**proven earlier** (a live run of the scenario's own work, 17 Nov to 3 Dec, mostly at 0 ms with the players together;
not repeated in this check),
**covered** (a scenario exists, not run live in this check), **failed** (a live run found a fault: owner named),
**not covered**.

## Actions

| # | Video | Action | Scenario | Status |
|---|-------|--------|----------|--------|
| 1 | 01:44 | Get out of the ship flown and board another of the player's own ships | seatsplit; the suit ops (suit_out, suit_to) | proven earlier |
| 2 | 01:50 | Fly through jump gates into other sectors | gates, gatesnear | proven earlier |
| 3 | 01:55 | Send a fleet ship from afar to a shipyard to have equipment fitted (cargo drones) | refitorder | proven earlier |
| 4 | 02:03 | Claim an abandoned ship (and later a ship whose pilot bailed out) | claim, provoke | proven earlier |
| 5 | 02:15 | Story: a contact by flying into a sector, the player headquarters claimed | mission sweep, story per player | proven earlier |
| 6 | 02:41 | Station plan at the headquarters: place storage and production modules | station build by clicks | proven earlier |
| 7 | 02:48 | Start a research at the headquarters (the Research menu, by click) | research (new) | **proven**: player 2 opened its Research menu by click, started Teleportation at its headquarters' module (then waiting for resources), Escape closed it; client 1's menu untouched; 2 clients, player 1 in another cluster, in sync at all 10,844 ticks |
| 8 | 02:56 | Ride a superhighway | highway, hudboxes | proven earlier |
| 9 | 02:57 | Discover stations, wharfs and shipyards on the way | explore | proven earlier |
| 10 | 03:09 | Pick up drops with the container magnet | magnet (new), magnetpair (new) | proven (2 clients: each player's drops back by its own key; 3 clients: see the magnet below) |
| 11 | 03:19 | Comm a faction representative and buy blueprints | reps | proven earlier |
| 12 | 03:59 | Attack a ship until it turns hostile and its pilot bails out | provoke | proven earlier |
| 13 | 04:13 | Pause the game in the middle of a fight | - | by design: a shared session does not pause for one player (leave: the Escape menu, the others play on) |
| 14 | 04:34 | Look at another ship's information and inventory | interact, other_ship_menus | proven earlier |
| 15 | 04:43 | Scan a ship in scan mode before stealing it | modes (scan mode) | proven earlier (the scan of a ship's cargo by the real scan key: open) |
| 16 | 04:50 | Fly in travel mode | modes, map_travel, apxtalk, dockfeed (new) | **proven** (run df3): player 2's travel drive and SETA on and off answered by X4's feedback for player 2 alone; the flight itself proven earlier |
| 17 | 04:57 | Sell a ship at a wharf | shipsell | proven earlier |
| 18 | 05:03 | Extend the station plan (storage, cross-connection, production) | station build by clicks | proven earlier |
| 19 | 05:36 | Long-range scan | modes (long-range scan) | proven earlier |
| 20 | 05:40 | Deploy satellites | deploy | proven earlier |
| 21 | 05:55 | Join a guild | - | not covered |
| 22 | 06:27 | Follow a mission's guidance (plot a course, scan the gates it names) | guidance, course_pos, mission matrix | proven earlier |
| 23 | 06:55 | Buy ships at a wharf or shipyard (a scout, miners, a courier) | shipbuy | proven earlier |
| 24 | 06:55 | Give a ship to a station (Mine or Trade for commander) | empire (new) | covered (new; not run live in this check: no test-PC window left) |
| 25 | 07:24 | Kill Xenon and criminal ships for reputation (police licence, rewards) | bounty, aim_target | proven earlier |
| 26 | 07:56 | Dock at a station (the dock request, the dock key, QuickDock) | dockpair, apart, dockfeed (new) | **proven** for player 3 (run df3: its dock key and QuickDock answered for it alone, docked beside player 2); open: player 2's scripted flight to the pad ran out of time on detours (granted, not docked; docking proven earlier), player 1's keys reached no feedback on any client |
| 27 | 08:01 | Trade one ware at a time from the docked ship's trade menu | trade | proven earlier |
| 28 | 08:07 | A fleet ship repeats trades in the background (repeat orders) | tradeloop | proven earlier |
| 29 | 08:18 | Refit the own ship's weapons at a wharf | refit | proven earlier |
| 30 | 08:37 | Move a pilot to another ship | crewmove, crew | proven earlier |
| 31 | 08:52 | Spacesuit: get out and launch EMP bombs | empbomb (new) | **failed**: player 2 got out in its suit, but the suit had the repair laser alone: a suit of players 2..N is built by the gate's MD (the respawn's Suit cue, standard issue), not from the player's own suit wares as X4 builds player 1's, so the bomb launcher it held (and its six EMP bombs) never reached the suit and no bomb could be launched; in sync at all 14,444 ticks. Owner: package 1, suit and seat (fix `712826966`, under way). With that fix every player's suit (1, 2 and 3) had the launcher set the same, but one short press launched no bomb for any player, player 1 included: the scenario's firing step (three presses after the launcher loads since `bbda9aaf6`, not yet run live) |
| 32 | 09:18 | Hack for blueprints in the spacesuit (control panels, signal leaks) | hack | proven earlier (control panels); signal leaks: see 37 |
| 33 | 10:49 | Reorder the station's build queue | - | not covered |
| 34 | 11:24 | Talk to a person on a station and take its missions (deliveries) | mission matrix, mission sweep | proven earlier |
| 35 | 11:51 | Mine asteroids by hand and pick up the pieces | mining (fleet miner only) | not covered (by hand) |
| 36 | 13:30 | Repeat orders with Collect Drops and Fly and Wait (the black market trick) | loopcollect (new) | covered (new; not run live in this check: no test-PC window left) |
| 37 | 13:48 | Scan signal sources for missions | modes (scan mode) | gap known: signal leaks are made only in player 1's space (docs/P1_ONLY_CONTENT.md L2/L3, owner p1only) |
| 38 | 14:04 | A fleet ship collects drops (Collect Drops order) | orders2 | proven earlier |
| 39 | 14:16 | Inventory: take items, craft, sell items to an item trader | inventory and crafting tests, itemtrader --sell (new) | proven earlier (take items, craft); selling to an item trader covered (new; not run live in this check) |
| 40 | 14:25 | Sell wares at a black market | trade (legal wares) | covered (no illegal ware) |
| 41 | 14:39 | Plan a second station on a new plot | station build by clicks | proven earlier |
| 42 | 17:25 | Station accounts: Empire Overview, Statistics, Transaction Log, take money out | empire (new) | covered (new; not run live in this check: no test-PC window left) |

## The container magnet (3 Dec playtest: cargo could not be picked up while holding the key)

- `magnet`, 2 clients, players in different clusters, 150 ms (two runs): each player dropped 20 and got them back
  holding O (player 1 after 93 ticks, player 2 after 133 at rest; 433 while its ship still cruised). With no key held
  for 450 ticks the drops stayed out. In sync at all 1,989 and 3,806 ticks.
- `magnetpair` run mp3, 3 clients, 150 ms: player 1 in another cluster never pressing O; players 2 and 3 400 m apart
  holding O in three phases (both stopped, overlapping; stopped, one after the other; moving), player 2 first. In sync
  at all 7,244 ticks. Every client read every player's magnet flag the same, and each flag followed its own player's
  key alone. X4 gives every drop in reach to the magnet that is on first: in both stopped phases player 2 took all 40
  (player 3's 20 as well, 400 m away) and player 3's key found nothing left. In the moving phase the ships flew at
  about 260 m/s and the drops lay 2.6 km behind when the key went down (no pickup; the phase now flies slower and
  holds the key at once; a run with player 3 pressing first is still owed).
- Fault found and fixed: another player's key showed X4's "Container Magnet activated / deactivated" notice on every
  client (the user, holding O, read "deactivated" when the other player let go) and started or stopped the magnet's
  hum on every client. The flag itself was always the right player's. Fix: commit `7788be5ea` (below).

## X4's input feedback per player

X4 answers an input on the PC it runs on: a ticker or HUD line, and with the voice setting a spoken line. Every client
replays every player's inputs, so every client showed every player's feedback: the magnet's notices, and docking
requests (4 Dec report: docking requests showed on both players' screens). The gate now hooks X4's one feedback worker (all
three families: actions, states, held keys): the input's own client shows its text as X4 does; the others run it
without its text. No feedback line is spoken in a session: whether X4 speaks one is each PC's own setting (Input
feedback: off, text, voice, text and voice), and the speaker's queue is simulation state, so a client set to voice
would queue lines the others did not. Proof in run mp3: client 1 held 16 calls (slot 2: 8, slot 3: 8), client 2 showed
slot 2's 8 and held slot 3's, client 3 the other way round; the same ticks and lines on every client; no call moved
the simulation's random word. Commit `7788be5ea` (with the magnet), merged on the release line as `f7a754c98`; the gate's
tests pass on the pinned 9.00 image.

## Docking, travel drive and SETA feedback (run df3)

`dockfeed`, 3 clients, 150 ms: player 1 at MMJ-623 in the start sector; players 2 and 3 together in another cluster at
BAQ-115. Each pressed the dock key, then QuickDock, then docked; player 2 also switched the travel drive and SETA on and
off. In sync at all 7,244 ticks. (The run's gate was the hook before voice was left out; every client's setting was
text, so no line was spoken either way.)

- Player 2's six feedback calls (travel on and off, SETA on and off, dock key, QuickDock) and player 3's two (dock key,
  QuickDock): own on the player's client, held on the other two, at the same ticks with the same lines everywhere; no
  call moved the simulation's random word.
- X4 gives these as spoken lines only (no text): with the default Input feedback setting (text) nobody hears them, and in
  a session they are left out for every setting (above).
- Player 1 docked at MMJ-623 and player 3 at BAQ-115. Player 2's docking was granted, but the scripted flight to its pad
  ran out of its step time on detours around the station (not docked; docking for player 2 proven earlier in dockpair
  and apart).
- Open: player 1's dock key and QuickDock reached X4's feedback on no client (the same on every client, so no cross-talk;
  why X4 gave them no line was not found).
