# Gravidar posts: history

What was found, and why the code is the way it is. The module:
`src/native/engine/determinism/scripts/radar/gravidar_posts.h`. Newest last.

## 2026-10-29: why

In census runs the attack script of a station entered its 'Station Attacked' handler on event_gravidar_has_scanned
of its station (decoded from the script RNG stack key), and that event fired on one client only, several times per
run. In one run the Gravidar digest parted first at such a tick, on the station unit's last-event time alone, with
its scan and due times equal on both clients: the scan result differed.

## The X4 mechanism

The apply (AI::ActiveGravidarUnit slot 7 `0x10acd70`) runs on the Gravidar thread inside the sector scan
`0x10b34c0`; `0x10b5410` calls it per entry of a group list with the entry as its result. It swaps the scan's
primary set into the unit (+0x68) and the old one into the entry (+0x10), both sorted by runtime ID, and posts
GravidarHasScannedEvent, setting +0xb8 to the scan time +0xa8, when a contact was added or removed, or 10 s after its
last post.

## What a row holds

After every keyed apply that posted (+0xb8 == +0xa8) the module merges the two sets and, for a change post, logs one
row: tick, unit key, set sizes, added and removed counts and the first eight of each as portable keys or, without
one, the runtime ID and class (vtable RVA, found through ComponentRegistry::Find). Timer posts are counted only.

## 2026-10-29: the scan's inputs per contact

The inputs come from the scan's own entries (0xc0 bytes, layout in gravidar_wide), alive until the sector's next
scan. The scanning unit's entry (the apply's result) gives its position (+0x70), range (+0xac), factor (+0xb0), size
(+0xa8), visibility (+0xb4) and flags (+0xb8..+0xbe as bits 0..6: live view, player view, +0x68 zero, due, active,
slot 4, +0x60), and its group in the sector's address-ordered zone groups (near or wide list). Every listed contact is
looked up among the sector's entries: its position, distance d, bound b = range * factor * (visibility + 1) + both
sizes (the pair check `0x10b4100` detects within b), visibility, size, flags and group, or z=- when the scan did not
gather it. Up to eight kept contacts with d >= 0.97 b follow as edge items. Floats are hex bits. Nothing is called
in X4 except the lookup, and nothing is written.

The one-sided drops were stations losing ships that had warped into a new temporary zone: a wide unit is applied
before later groups are checked against it (gravidar_wide), so such a row shows the dropped ship gathered, within its
bound, in a near list of a group after the station's. Joined by (tick, unit) across clients, a row on one client
only names the contacts that changed there. The per-tick status adds an order-free digest of the change rows
(portable parts only), so the first tick where it differs is the first one-sided change.

## 2026-11-07: the probe

native_gate_gravidar_posts_probe = {unit, contact} logs every apply of one unit, posted or not, with probe=1: the
contact in plus= when the applied set holds it, in minus= when not, with its scan entry as the walk finds it. It was
made for a joiner's unit that dropped a contact at about 1.5 times its bound while the session kept it with the same
scan time; only change posts have rows, so the keeping side showed nothing without the probe. The contact may be a
created ID (an object made after the load): a station's scan once took a created 0.9 m object at 99.6% of its bound
on one client only.

## 2026-12-02: both X4 builds

The addresses map to the hotfix build through the build table.
