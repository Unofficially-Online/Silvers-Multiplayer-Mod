# One slow or far player: what it costs the others, and what to do (design, 6 Dec 2026)

Agreed with the coordinator on 6 Dec. Nothing here is built unless it says so. Delays are calculated
(steps x step time, pilot delay = k + 2), step rates come from the simulation with the real relay code
(`tests/test_native_gate_adaptive.py`) unless marked otherwise; the pings of the examples are assumed.

## Order of work

| | Work | State |
|---|---|---|
| 1 | Confirmation window 16 | `contrib/ferrite-window16`, gate tests and live proof owed |
| 2 | Dynamic step rate | `contrib/ferrite-dynrate`, gate tests and live proof owed |
| 3 | Host rule for a player who cannot keep up | not started |
| 4 | Input delay per player ("nobody worse") and by step rate | design below |
| 5 | Log router types and connection results | design below |
| 6 | Hole punching to the host's relay | design below |
| 7 | Direct links between players, with 4 | design below |

Left out on purpose: a slow PC that draws less, and playing on without a player during a hitch.

## What holds the others today

1. **The confirmation window.** A client runs at most W steps past the newest step that every player's report
   confirmed at the relay. W = 8 meant pings of 20 and 250 ms ran 29 steps a second at 35 Hz, 20 and 200 ms 42 at
   60 Hz; W = 16 gives the full rate. It costs no input delay. Desyncs show up to 8 steps later, and play sessions
   only log those.
2. **The input window k, at most 8.** Pings that are equal and large meet this instead: 250 and 250 ms run 32 steps a
   second at 35 Hz, 200 and 200 ms 42 at 60 Hz, whatever W is. Raising it belongs to work 4 (the same rules, and the
   own-ship prediction's horizon of 10 steps).
3. **One delay for all.** Every permit names one proposal tick for all slots, and `pilot_delay` / `wire_lookahead`
   are single numbers read in about 20 gate files.
4. **A slow PC.** Every client simulates everything; only the step rate can give way (work 2).

Drop-in games run protocol 4 (hot join refuses protocol 5), so none of 1, 4 or 7 reaches them until hot join does.

## Work 3: the host rule

The host sets the lowest step rate (the range of `native_gate_tick_dynamic`). A player who cannot hold it for 30 s is
named to everyone; the host chooses to wait or let them go. No automatic removal for slowness: only today's drop of a
client that answers nothing for 15 s (`PLAY_STALL_DROP_S`).

## Work 4: the delay per player, and by step rate

With forwarding, player i's input reaches j after half of each one's round trip. Clients may run at different phases,
so what must hold is per pair: `(k_i + k_j) * step >= r_i + r_j + 2 * margin`. A pair's total is fixed; it can only be
split. So with two players one gains what the other loses (apart from rounding to whole steps), and with three or more
the pairs that are not the worst one gain. At 35 steps:

| Ping | Today | Nobody worse | Own ping only |
|---|---|---|---|
| 20 ms | 257 ms | 171 ms | 114 ms |
| 60 ms | 257 ms | 200 ms | 143 ms |
| 120 ms | 257 ms | 257 ms | 200 ms |
| 250 ms | 257 ms | 257 ms | 343 ms (k = 10) |

Build **nobody worse**: no player gets more than today's shared delay, each other the least that covers its pairs.
The k+1 pilot delay (turnfeel / feel2) takes one step (29 ms) off every figure and fits: hook on the inputs taken.

The delay should also follow the step rate: it is counted in steps, so 10 steps are 286 ms at 35 Hz and 500 at 20.
Lowering k alone gains nothing, because the plan fixes the pilot delay; and with forwarding k cannot change at all
(`policy()` returns, and the client's `adapt_fwd_window` needs exactly one schedule entry). It also caps the rate: a
30 Hz session can rise to 31 Hz at 150 ms and 33 at 200, since k was planned for 30 (`rate_net_max`).

Both are one mechanism: a delay per slot, changed at an agreed step, announced like a rate entry. Shorter: the records
captured for one step are merged. Longer: the last record is repeated. Wire: a source tick per slot in the permit.

## Work 5 to 7: direct connections

Direct links help when two players are nearer to each other than to the relay. When the relay runs on the host's PC, two
players already have the direct path, so more games hosted that way (6) comes before links between players (7).

| Game, 35 steps | Today | Direct links | With work 4 |
|---|---|---|---|
| 2 players, host runs the relay (80 ms apart) | 114 ms | 114 | 114 |
| 2 in Europe (30 ms apart) through a US server | 171 | 86 | 86 |
| US + Europe through a US server | 143 | 143 | 114 / 143 |
| US host + 2 in Europe, US server | 200 | 143 | 143 host, 114 friends |
| The same, server in Europe | 143 | 143 | 143 host, 114 friends |
| 2 US + 2 Europe, US server | 200 | 143 | 114 to 143 |

**Fallback is per pair and automatic:** the relay's copy comes anyway and the first copy counts. In the US + 2 Europe
game a lost US-Europe link still gives 143 ms; losing the link between the two friends gives 200 again (with work 4:
host 86, friends 171 and 200).

**5. Logging.** We have no figures on how many games could be direct. First: each host's and player's router type (the
classes of `lockstep_nat.h`) and which way the game was connected, in the problem reports. No addresses.

**6. Hole punching to the host's relay.** Today a game is direct only if the master's probe reaches the host
(UPnP / NAT-PMP / PCP and an open Windows Firewall), else it goes through the server. With punching, the relay and each
player send to each other at once. The packets must leave from the relay's own UDP port and from each game's own
socket, so both must learn their public address from that socket. Replies to outgoing traffic normally pass Windows
Firewall (not tested by us). Session files keep going through the master (a direct game also needs a TCP port today).
In our NAT simulations only a symmetric router against a symmetric or port-restricted one fails, without a mapping
(`reports/LOCKSTEP-NAT-TRAVERSAL-20261101.txt`).

**7. Direct links.** Protocol 5 already runs steps on copies from the relay (NGFWD) and checks them against the permits
(stops 114, 115), so a link is the same record by another path. To build: the peer socket and NAT core
(`lockstep_peer.h`, `lockstep_nat.h`: protocol 4 only today; gate, probe and relay refuse them with protocol 5), and the
relay's plan from the pairs' measured pings. A record counts only from that player's verified address.

**Privacy (agreed).** Public-lobby games: through the server, nobody sees an address. Invite-code games: direct to the
host, as today, and the page says so. Links between players: off until both players of the pair turn them on. A second
relay server near players would give much of the gain with no address shared (relays on other servers: not built).

## Shared save pauses

X4 writes the whole world (about 360 MB of XML) on its main thread while every PC stops at the same step: 2.8 s on
average over 70 saves logged on 5 and 6 Dec, 3.8 s at most. Compression is already at its fastest level; without any, a
save took 2.3 to 2.7 s. Shorter: one PC saves for all, which needs a save's side effects on the others and playing on
without that PC. In the test logs of those days 152 of 184 hitches of players were every PC together, 32 one PC.
