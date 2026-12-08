# Event RNG: history

What was found, and why the code is the way it is. The module: `src/native/engine/determinism/random/event_rng.h`.
Newest last.

## 29 Oct: traders parted at a trade search

In long runs a class of transporters parted around tick 3600: the roots were all traders, and each parted at a trade
search before its motion did. One trader's pilot ran order.trade.middleman under the same key with 4 draws instead
of 2 (shuffle_list of the find_sell_offer result: N-1 draws for N offers), searched again 84 ticks later than on the
other client and left its station 163 ticks earlier; another's pilot ran trade.find.free with 98 draws instead of 97
and docked 36 ticks earlier. No find_* candidate list differed before that: the trade offers themselves did.

The save's 2727 UpdateTradeOffersEvents (U::UpdateTradeOffersEvent `0x2ac17b8`, type 0x215) are due at 56..68 s,
ticks 2935..3655 (game time 7.083 + tick/60): the first wave of offer updates lands exactly in the window where the
class starts. Their handler path draws from the delivering thread's word (TLS slot 0 `+0x318`):
Container::UpdateTradeOffers `0x4079e0` -> economy update `0x431f90` (its next run `+0xa38` and `+0xa28`: inline PCG at
`0x432b70`, `0x14ddf70`, Random::FloatRange `0x14ddc90`), the lazy production update `0x41a910` -> `0x761720`
(production timing: FloatRange on the word) and the reschedule `0x407160` (inline PCG on the word: now + max(d, 5) -
4 + r % 10). Due events run on the MoveWorker in GameClient::Move (VBI slot 3) after the per-frame seed of that word,
so those draws agree only while every earlier consumer of the frame drew identically. In the run that parted, the
frame word parted at 1078 and in 37 ticks before 3600, several inside the first wave; in the runs that held, it
agreed until 3601. The same mechanism as the engine refresh (engine_rng.h), for every listener at once.

## The scope

'key': the native DeliverEvent call runs with the word =
`lockstep_seed(EVENT_RNG_DOMAIN, tick, source key, event vtable RVA, due bits, class)`, where the source key is the
source's saved or created portable ID; a source without one (runtime only, class none) uses its own vtable RVA as the
key. Both are equal on two clients that deliver the same event at the same tick (event_order fixes the delivery
order; the seed does not depend on it). The caller's word is put back afterwards, also when an exception unwinds, so
a handler's draws neither depend on nor shift any other consumer of the frame. Nested scopes (script RNG, actor
scopes, a nested delivery pass) open and close inside as before. 'observe' leaves the word native and only counts
the handler's draws (rows carry the entry word, so two clients' rows show where the natural word already differed).

Rows (EVENT_RNG_ROW, deliveries that drew): tick, class, key, source and event vtable RVAs, due time bits, entry word,
draws (steps of the engine PCG from the scope's start word to its exit word; -1 above the cap). The status carries
cumulative deliveries, keyed, local, drawn, draws, unknown, trade-offer deliveries and their draws, foreign, boot,
and order-free keyset and drawset sums that two clients compare tick by tick. The same day: a row window (every
delivery of ticks [from, to], at most 600 ticks, draws=0 too) to see deliveries one client makes and the other not,
whatever their draws, and a configuration rerun with the same window is accepted.

Fail closed (stop 151): a delivery in an admitted frame off the MoveWorker or without a TLS word, an unwound scope, or
the event order redirect gone or failed while armed. Pins: Random::FloatRange `0x14ddc90` and the reschedule
`0x407160`, which both step the word with the PCG the step count assumes. Nothing in the image is patched.

## 7 Dec: deaths due as the save loads

A battle save held a fighter's kill due at the very time it was saved: it died in the load, on each PC's own word,
so its wreck drifted and its wares fell differently on each, and thousands of ticks later a carrier's get_safe_pos
past that wreck gave two goals. Fourteen ships died so in every load of it. Boot and loading deliveries are now keyed
too ('key'), at tick 0, the word put back (counted as boot and boot_keyed); they count nowhere else and never stop
the session.
