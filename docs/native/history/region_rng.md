# Region RNG: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/random/region_rng.h` (before the move `lockstep_region_rng.h`). Newest last.

## 29 Oct: a sector's ships parted in health only

In several census runs (a war, a war with spawns, and a calm one) the same 357 imported objects parted in the health
part only (stored hull and shield fields), first visible at capture 180, 240 or 300 depending on the run, and another
run showed none within 600 ticks. They were every ship of six zones of one sector, plus the shield generators and
weapons of two XL carriers parked there. All had attention 2 and the save already recorded them as attacked by the
sector itself ("hitbyareadamage"). Motion and timing stayed equal, AI and MD script draws stayed equal (the same
execution order every tick). Both clients changed the health of every ship of one zone in every 60-tick window from
60 on; the values only stopped agreeing.

## The mechanism (X4 9.00, static)

The sector's hazard region is a U::Region (cluster child, vtable `0x2b2ad60`). Its Move (slot 674, `0x767410`,
dispatched by the component walk on the simulation thread through `[vtable+0x1510]`) first calls slot 8 of every
field in its field vector (`+0x288..+0x290`). U::Regions::DamageField slot 8 (`0xee16a0`) runs a pass when the TLS
game time exceeds its due time (`+0x10f8`): every matching object of the sector's zones takes damage proportional to
dt = now - last pass (`+0x10f0`) through a FixedDamageSource (`0xee1a50` -> Destructible::ApplyDamage, shields first,
attacked event kind 6 with the sector as attacker). Then last = now, and the next due time is now + 0.1 s when any zone
has attention >= 5, else now + 1.0 s + Random::FloatState(TLS+0x318, 0.1).

That low-attention jitter is a natural draw of the shared simulation stream in the middle of the walk: the gate
reseeds the word once per frame, but any earlier walk consumer that drew a different number of times (the end-of-frame
word already differed on 40..450 of 600 ticks) shifts it. One different jitter moves the next pass by up to six ticks,
the pass after it draws from another frame's stream, and dt-proportional damage makes the stored hull and shield
values of the whole sector disagree at every later capture. The onset depends on whether a pass lands on such a frame,
hence the run-dependent onset. No wall clock, job, other thread or address-ordered container is involved (the zone
and object iteration follows child-index vectors; there is no draw per object).

## The fix

The U::Region slot 674 data pointer (`0x2b2c270`, no thunk) is swapped for the gate's Move. On the simulation thread
in boot phase 3 every Region::Move runs in a scope keyed by
`lockstep_seed(REGION_RNG_DOMAIN, tick, region saved ID, 0, ordinal, 0)` (ordinal = that region's Moves in this tick,
normally 1) and the caller's word is restored afterwards, also when unwinding. All draws
of the region's fields (and of nested script scopes, which key themselves) then depend only on tick and region
identity; later walk consumers see the word they would have seen without the region. A region without a saved ID is
never given a made-up key (counted as unmapped, natural stream). Rows: one per DamageField pass (due time changed),
with the word the pass drew from, the generator steps of the whole Move, and the new last and due times as exact
double bits; a per-tick dueset sums (region, field, due) so two clients compare in one field. Another thread, boot
phases before 3 and nested Moves run natively and are counted (`threads=`, `passed=`, `nested=`). 'observe' derives
the same keys without writing the word. Failures (no thread word, an unreadable region identity or field vector, an
exhausted ordinal table, an abnormal unwind) stop the gate with reason 93; the stop restores the slot.

Pins: Region::Move (the field vector `+0x288`/`+0x290`, the slot-8 calls, then the walk), DamageField slot 8 (its
thread time, due, last and jitter layout) and both vtable slots.

It shipped off by default and is now a session default (`native_gate_region_rng = 'key'`).

## 30 Oct

The Linux gate keys the same updates with its own slot, Move and pins.

## 29 Nov: the walk remembered

A profile of a long flight spent about 1.4 ms of every step in this module's walk of the field vectors: 461 Region
Moves a tick, each walk reading every field's vtable, one cache miss a field, for some 14 DamageFields a tick in all.
A region's vector holds the same field objects tick after tick, so its DamageFields are found again by the vector's
contents (place, length and a hash of its pointers, read in one copy) and each one's vtable is checked again; another
vector (a field added, removed or replaced, another place) is walked again. Nothing the walk finds reaches the
simulation (rows and status only). With 1,024 direct-mapped entries 35% of the calls still walked, because regions
sharing a slot pushed each other out every tick: the memo is now 4,096 entries in pairs of two ways.
