# Offer discovery: history

What was found, and why the code is the way it is. The module: `players/missions/offer_discovery.h`, armed with
missions per player (`mission_owners.h`). Newest last.

## 4 Dec 2026: the one MD event the clients did not share

A trigger audit of a three-client session found `event_player_discovered_mission_offer` the only MD event the clients
did not share. Each client raised it on player 1 at its own time, when its own UI listed the offers; the others never
saw it. Its stock listener (md.GenericMissions OfferDiscovered) changes the offer's `$MinDistance`, the distance at
which the offer goes away again, so the offers of the clients could drift apart.

## What X4 does (pinned 9.00)

The offer list exports GetNumCurrentMissionOffers (0x19ab10) and GetCurrentMissionOffers (0x18bd10, with showninbbs)
walk the mission manager's offers (manager +0x48..+0x50, entries of 0x350 bytes; an entry whose +0x2e0 is set is
skipped) and ask 0x114f180(entry) whether to list it. That routine reads X4's player (universe 0x3d198f8, +0x230) and:

- no entry (+8 zero), or its place (+0x10) of class 0x5f whose +0x2e0 is clear: not listed;
- not listed unless one of the offer's spaces (+0x20..+0x28) is an ancestor of the player (0x114f0f0);
- an offer in the player's offer memory (player +0x890a0; its vtable +0x30 is `has`) is listed; its time there is
  refreshed (vtable +8) when the offer is seen (0x114efd0: no place or radius, or the player within the offer's radius
  +0x18 in the place's sector, class 0x58);
- an offer not in memory is listed when seen, and 0x72b060(player, entry, 1) adds it to the memory and posts
  U::PlayerDiscoveredMissionOfferEvent (vtable 0x2baac08, the offer at +0x18) on the player: MD's
  `event_player_discovered_mission_offer`.

A third caller, 0xdc7903 (in UniverseMapBehavior, through 0x114f150), walks a list of its own. So a read that looks
like a query changes the player's memory and raises an MD event, on the client whose UI asked, when it asked.

## The fix

The routine's entry is hooked. Outside the gate's own pass it gives the same "listed" answer without changing anything
(the checks above in X4's order, with X4's own two predicates and the memory's own `has`): every client's menus list
what X4 would, from that client's view of the player.

The changes happen only in the slots' pass (frame thread, no scope open, every 30 ticks at phase 13, the same on every
client): for slot 1 outside every scope (X4's player is player 1), for slot k inside slot k's scope (X4's player is
player k there). X4's own routine runs for every offer the list exports would ask about that client k's lists show:
slot k's own and nobody's, not another slot's (the probe's offer lists, `own_offer` in native_gate_ui_replay_core.lua;
`mpp_slot_of` of the offer's cue). So each player's offer memory is that player's, and the event is posted on player
k at the same tick on every client.

X4 posts the event at once (PostEvent 0x99a3f0, immediate), so its listeners on player k run there, inside slot k's
scope. The one stock listener is the offer's own (OfferDiscovered, in each offer's instance, registered on its owner's
player). Listeners that unowned scripts keep on player 1 hear player 1's discoveries only: the gate's forward hands
over deferred and place events, not this immediate post.

Behaviour change, by name: an offer is discovered when its player is in its space and within its radius, checked every
second, not only when a menu asks (the map and the mission list asked whenever they were open).

The hook: the routine's first two instructions (`mov [rsp+8], rbx; push rdi`, 6 bytes) become a 5-byte jump to a page
within a 32-bit jump's reach. The page holds the stub at +0 (`mov rax, ofd_entry; jmp rax`) and the trampoline at
+0x20: the six original bytes, then an absolute jump back to the routine at +6. The entry is written by
compare-and-swap (`view_cas_bytes`) and restored the same way at the session's end.

If somebody else rewrites the routine's entry later, the pass stops and the status says `lost`: the menus would change
the memory again on their own client, which the pass cannot make the same everywhere.

Pinned: the routine, its two predicates, the memory add with the event's post. Otherwise the module stays off and the
status says why. No Linux twin: mixed Windows/Linux games set it off.
