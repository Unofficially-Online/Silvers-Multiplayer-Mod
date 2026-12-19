# Price owner: history

What was found, and why the code is the way it is. The module: `players/factions/price_owner.h`. Newest last.

## How X4 files a player's price modifiers (9.00)

A price modifier (a discount or a commission at a station or with a faction) belongs to a player object: its
lists start at player +0x8a3c0. When one is added (0x722e70) X4 updates the player's modifiers (0x724410) and
pushes each into the list the station (container +0x6e8 / +0x6f0, through 0x3f8da0 / 0x3f90a0) or the faction
(0x9dcb50 / 0x9dca70) keeps per receiving faction. The removals (0x723a50 for a station, 0x723e40 for one
modifier) take the entry out of the same lists. All three name X4's player faction (the global the company
accounts module also reads, 0x38f4bd0) as the receiving faction, nine loads in all, whichever player object they
work for.

| Function | Player kept in | Loads (9.00) |
|---|---|---|
| update 0x724410 | r13 (`mov r13, rcx` at 0x724469) | 0x724775, 0x7247f1, 0x724b44, 0x724b63, 0x724bcc |
| a station's removal 0x723a50 | r14 (`mov r14, rcx` at 0x723a81) | 0x723a98, 0x723ada |
| one modifier's removal 0x723e40 | rsi = player + 0x8a400 (at 0x723e5b) | 0x723eed, 0x723f81 |

Each load is `mov rdx, [rip + player faction]`; a call, a `test` or a `xor` follows, so the flags are dead there.
The hotfix (634655) has the same instructions 0x120 bytes later.

## 18 Dec 2026: player 2's reward discount gave player 2 nothing

The owner's hand-test (own companies): scanning a signal leak as player 2 gave no reward. The leak's reward is a
discount at the station for the scanning player (player 2's object). Measured in a staged two-player game
(own companies, in sync 10,921 ticks): player 1 given a discount of 20 and player 2 one of 100 at the same
station; the game said player 1 has the discount and player 2 has none, straight after the grant; player 1 paid
2.75 a unit, player 2 the full 19.75; PC 2's trade menu showed player 1's discounted price. Player 2's discount had
been filed under X4's player faction, which is player 1's company. A trade at the station takes the modifiers
filed under the buying ship's owner (player 1's ship got its discount, player 2's ship none), so filing a slot's
modifiers under its own faction is what the trade needs.

## The fix (S1, simulation)

- Each of the nine loads calls a stub on a page of ours. The stub keeps every register X4 may hold live there
  (rax, rcx, r8-r11, xmm0-5), passes the player from the register the function keeps it in, and returns the
  answer of `pown_filing` in rdx.
- `pown_filing`: slot k's player (k >= 2) answers slot k's own faction (its ship's owner: x4lan_player<k> in
  factions mode); any other player (player 1's) X4's player faction as it stands. In coop every slot's faction
  is X4's player faction, so nothing changes. A slot without a ship answers X4's player faction (counted:
  unowned=).
- The answer depends on the player and the slot's faction alone, so it is the same on every PC.
- Fail closed: the nine loads and the three instructions that keep the player are pinned by their bytes (both
  builds through the build table). A refused arming leaves X4 as it is and the status says why; the probe then
  stops the session.

## The fix (S2, presentation only)

- The UI's discount lookup (0x722c00, its first argument the player) is asked only by UI paths: the trade menu's
  data (0x2e8500), a build's ware price (0x1ca200) and seven component data getters. They hand it X4's own
  player, player 1's object, on every client, so PC 2's trade menu showed player 1's discounted price.
- The lookup's first instruction (`mov [rsp+8], rbx`, five bytes, pinned with the three after it) becomes a jump
  to an entry stub that keeps the caller's registers, asks `pown_lookup` with rcx, runs the moved instruction
  and jumps back past it.
- `pown_lookup`: inside client k's presentation scope (k >= 2, on the UI thread), handed player 1's object, and
  slot k with a company of its own (its faction is not X4's player faction as the simulation knows it):
  slot k's player. Anything else: as handed.
  So coop's menus show what they showed before. No simulation reads it.

## 18 Dec 2026: the first test game (price1, S1 + S2) and what it showed

- The staged grant was not the reward's path. The script action that gives a discount, with the player's faction
  as the target, always files it on X4's own player object (player 1's), whichever slot's scope runs it; with
  any other faction it writes the station's per-faction list directly. So neither grant ever reached player 2's
  object (the game said player 2 has none, and the nine loads were never asked for it). The leak's real reward
  is given by the player object's own update (it runs for every player object) to the scanning player's object,
  then filed through the nine loads: that is the path S1 changes, so S1 stays.
- Player 1 bought before its grant in that game (a timing fault of the staged game), so its full price there
  says nothing about the fix.
- PC 2's menu showed player 1's discounted price in both games, with S2 and without: the price the trade menu
  shows does not come from the discount lookup (S2 changes the list of discounts only).

## Where a trade's price takes the discount (9.00)

- The trade's unit price (0x8918b0: the trade, the amount, the buyer) multiplies the offer's price by the
  station's discount and commission kept for the buyer's owner (`GetOwner`, virtual slot 706; the station's
  per-faction lists through 0x3f8ff0 / 0x3f92f0). The simulation's trade (the transfer step 0x40bac0 of a trade
  action, a container's virtual slot 85, the credits due from player trades) passes the buying ship, so a
  trade is paid with the discount filed under its ship's owner: with S1, slot k's own company's.
- The trade menu's data (0x2e8500) asks the same unit price twice (0x2e8710, 0x2e8854) with X4's player object
  as the buyer, loaded by `mov r8, [rsi]` (rsi = the universe's player cell) at 0x2e8705 and 0x2e884e: every
  client is shown the price for player 1's company.

## The fix (S3, presentation only)

- Each of the two loads and the instruction after it (`mov edx, 1`; `mov rcx, r15`) become a call to a stub
  that keeps every register but r8, asks `pown_buyer` with the player in [rsi], puts the answer in r8 and runs
  the moved instruction. The eight bytes at each site are pinned (the hotfix has them 0x120 bytes later).
- `pown_buyer`: inside client k's presentation scope (k >= 2, on the UI thread), handed player 1's object, and
  slot k with a company of its own: slot k's ship, whose owner is slot k's company, so client k is shown the
  price its own trade pays. Anything else (client 1, coop, a slot without a ship): as handed. Counted by slot
  in the PRICE_OWNER row (priced_by).
