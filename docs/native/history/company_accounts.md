# Company accounts: history

What was found, and why the code is the way it is. The module: `players/factions/company_accounts.h`. Newest last.

## How X4 handles a container's money (9.00)

A container (ship, station) may hold an account of its own (container +0x700 its handle, +0x708 "own"). Money paid to
a container (Container::AddWares 0x400540, a sale's income among others) goes into that account when it has one
(0x173c80), else into its owner faction's (FactionClass::AddMoney 0x9dc550). An NPC ship carries one. When a container
becomes the player faction's, X4 drops the account, hands its money to the player faction and points the container
at the owner's account (0x3f8a00, 0x3f88e0).

X4 asks "is the owner the player faction" (g_PlayerFaction, global 0x38f4bd0; the owner is vtable slot 708, +0x1620)
at two places:

| Place | Region | Owner call | Destination |
|---|---|---|---|
| A: the container's owner update (Container vfunc 9) | 0x3f6464 | 0x3f646a | 0x3f64a3 passes g_PlayerFaction to 0x3f8a00 |
| B: the account's hand-over | 0x412461 | 0x412464 | `cmove rbx, g_PlayerFaction` at 0x412474, then 0x3f8a00(container, rbx) |

The pinned instructions (`g` is g_PlayerFaction):
- A: `mov rax,[rsi]; mov rcx,rsi; call [rax+0x1620]; cmp rax,[g]; jne; ...; mov rdx,[g]; call 0x3f8a00`
- B: `mov rax,[rdi]; call [rax+0x1620]; cmp rax,[g]; mov rcx,rdi; cmove rbx,[g]; mov rdx,rbx`
- C (below): `mov rdx,[rdi]; mov rcx,rdi; call [rdx+0x1620]; mov rcx,[g]; cmp rax,rcx; jne`

## 30 Nov 2026: a player 2 sale paid nothing

For a player 2..N's own faction (x4lan_player<k>) both places answer "an NPC's": its ship kept an NPC account and
what it earned stayed in the ship. In a live factions run player 2 sold wares and nothing reached player 2's account.

## 1 Dec 2026: the surplus hand-over (third place)

A breakpoint trace of a sale: the station pays the seller ship's own account (0x173c80, called from 0x40ed80 inside
Container vfunc 85, the account created when needed). Then 0x4123c9 hands what the ship holds beyond what its trades
need back to its owner, ONLY when the owner is g_PlayerFaction (owner call 0x4123cf, `mov rcx, g_PlayerFaction` at
0x4123d5, `cmp rax, rcx`, then 0x3f8320(container, amount, rcx, 0x16), or the commander's account). Player 1's 373 Cr
reached its account 3 s later; player 2's stayed in its ship. The same test decides a station's surplus.

## The fix

- At A and B the owner call answers X4's player faction of the moment when the owner is a player's own faction, and
  the place that then names the player faction as the money's destination names the owner instead. So a player's own
  company drops a ship's NPC account and receives its money exactly as player 1's company does.
- At C (the surplus) the owner call answers X4's own owner; the player faction X4 reads for the compare and as the
  destination is that owner when it is a player's own faction, X4's player faction otherwise.
- The answer depends on the owner alone, so it is the same on every client. In coop no container belongs to a pool
  faction, so nothing changes.
- The destination cell is written by every owner call and read by the stubs. The destinations are patched first:
  with them in and the owner calls still X4's, the destination is X4's player faction.
- The stubs on our page: the owner calls jump to `cacc_owner` / `cacc_owner_real` (a call site, so X4 expects the
  call's volatile registers gone). A's destination stub is `mov rdx, &cacc_dest; mov rdx,[rdx]; ret`, C's the same
  with rcx. B's starts with `jne` past the load, so rbx changes only when the compare said equal, as the `cmove` did.
- C's owner call crosses a 16-byte block, so it is written whole before the first tick (no compare-and-swap); nothing
  runs in the regions then.
- Fail closed: all three regions are pinned by their bytes (the calls, the compares and g_PlayerFaction's
  displacements). A refused arming leaves X4 as it is and the status says why; the probe then stops the session,
  since a company's income would otherwise be lost.
