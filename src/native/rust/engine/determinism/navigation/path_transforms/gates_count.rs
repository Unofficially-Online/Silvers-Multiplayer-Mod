//! Dock gate rows (diagnostic, with the dock rows): a row per ship whenever the dock branch's entry tuple changes,
//! read at the start of every Steering update, from its first update with the dock flag set (new=1) to the first
//! without, when the ship is forgotten. Keyed by the ship and its runtime ID; ships without an update for
//! GATE_FORGET ticks are forgotten at the next multiple of it, the same on every client. Read-only.
use x4::data::{component, flight_control_model, navigation_agent, steering_flight_control_model};
use x4::{Address, OwnCells, gate};

use super::c_api;
use super::rows_write::{gate_row_write, read_bank};
use super::state::STATE;
use super::types::{GATES, GateCells, INPUT_BYTES, TUPLE_BYTES};

/// The table's index mask.
const MASK: usize = GATES - 1;
/// Fibonacci hashing's multiplier (2^64 / golden ratio).
const GOLDEN: u64 = 0x9e37_79b9_7f4a_7c15;
/// The hash's shift: the top 14 bits.
const SHIFT: u32 = 50;
/// Ships held at most: three quarters of the table.
const LIMIT: u32 = (GATES as u32) * 3 / 4;
/// Bytes from one bank's dock ID to the next (the navigation agent's DOCK_IDS: `+ read bank * 8`).
const DOCK_ID_STRIDE: usize = 8;

/// The table, allocated once (C's ptf_gates_alloc); None when the allocation failed.
pub fn table_allocate() -> Option<OwnCells<GateCells, GATES>> {
    if STATE.gates.table.get().is_none() {
        STATE.gates.table.set(OwnCells::allocate());
    }
    STATE.gates.table.get()
}

/// A ship's home slot (C's ptf_gate_slot).
fn home_slot(ship: Address) -> usize {
    ((ship.value() as u64).wrapping_mul(GOLDEN) >> SHIFT) as usize & MASK
}

/// Every field of an entry zero (C's memset).
fn entry_clear(entry: &GateCells) {
    entry.ship.set(Address::NULL);
    entry.id.set(0);
    entry.seen.set(0);
    entry.full.set(0);
    entry.cheap.set(0);
    entry.tuple.set([0; TUPLE_BYTES]);
}

/// The entry of a ship, by linear probing from its home slot (C's ptf_gate_find).
pub fn gate_find(table: &OwnCells<GateCells, GATES>, ship: Address) -> Option<usize> {
    let rows = table.rows();
    let mut i = home_slot(ship);
    for _ in 0..GATES {
        let held = rows[i].ship.get();
        if held.is_null() {
            return None;
        }
        if held == ship {
            return Some(i);
        }
        i = (i + 1) & MASK;
    }
    None
}

/// A new entry for a ship, None when the table is three quarters full (C's ptf_gate_insert).
fn gate_insert(table: &OwnCells<GateCells, GATES>, ship: Address) -> Option<usize> {
    if STATE.gates.count.get() >= LIMIT {
        STATE.gates.full.set(STATE.gates.full.get() + 1);
        return None;
    }
    let rows = table.rows();
    let mut i = home_slot(ship);
    while !rows[i].ship.get().is_null() {
        i = (i + 1) & MASK;
    }
    entry_clear(&rows[i]);
    rows[i].ship.set(ship);
    STATE.gates.count.set(STATE.gates.count.get() + 1);
    Some(i)
}

/// An entry forgotten; the backward shift keeps every probing chain whole (C's ptf_gate_erase).
fn gate_erase(table: &OwnCells<GateCells, GATES>, at: usize) {
    let rows = table.rows();
    let mut i = at;
    let mut j = at;
    entry_clear(&rows[i]);
    STATE.gates.count.set(STATE.gates.count.get().wrapping_sub(1));
    loop {
        j = (j + 1) & MASK;
        if rows[j].ship.get().is_null() {
            return;
        }
        let home = home_slot(rows[j].ship.get());
        if (j > i && (home <= i || home > j)) || (j < i && home <= i && home > j) {
            let (from, to) = (&rows[j], &rows[i]);
            to.ship.set(from.ship.get());
            to.id.set(from.id.get());
            to.seen.set(from.seen.get());
            to.full.set(from.full.get());
            to.cheap.set(from.cheap.get());
            to.tuple.set(from.tuple.get());
            entry_clear(from);
            i = j;
        }
    }
}

/// Gate tick (main thread, no pass running): forget the ships not updated for GATE_FORGET ticks (C's
/// ptf_gate_sweep).
pub fn gates_sweep(now: u64) {
    let Some(table) = STATE.gates.table.get() else {
        return;
    };
    STATE.gates.lock.with_exclusive(|| {
        let mut again = true;
        while again {
            again = false;
            for i in 0..GATES {
                let entry = &table.rows()[i];
                if !entry.ship.get().is_null() && entry.seen.get() + super::types::GATE_FORGET <= now {
                    gate_erase(&table, i);
                    again = true;
                }
            }
        }
    });
}

/// `N` bytes at `at` by the guarded read, zeros where unreadable (C's `(void)read_local` into a zeroed value).
fn bytes_at<const N: usize>(at: Address) -> [u8; N] {
    let mut bytes = [0u8; N];
    let _ = at.read_into(&mut bytes);
    bytes
}

/// The start of a Steering update (flight.h): the ship's dock branch entry tuple, and a dock gate row when it
/// changed (C's ptf_gate_note).
pub fn gate_note(model: Address, time: f64, cheap: bool) {
    let Some(table) = STATE.gates.table.get() else {
        return;
    };
    if !STATE.rows.dock_rows.is_set() || STATE.ring.get().is_none() || model.is_null() {
        return;
    }
    let Some(agent) = model.offset(flight_control_model::proposed::AGENT).read::<Address>() else {
        return;
    };
    if agent.is_null() {
        return;
    }
    let Some(ship) = agent.offset(navigation_agent::COMPONENT).read::<Address>() else {
        return;
    };
    if ship.is_null() {
        return;
    }
    let Some(id) = ship.offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return;
    };
    let avoid = bytes_at::<1>(agent.offset(navigation_agent::proposed::AVOID_FLAGS))[0];
    let mut tuple = [0u8; TUPLE_BYTES];
    let mut inputs = [0u8; INPUT_BYTES];
    let bank = read_bank();
    let pending = model.offset(steering_flight_control_model::PATH_JOB).read::<u64>();
    tuple[0] = u8::from(pending.is_some_and(|job| job != 0));
    tuple[1] = avoid;
    let _ = agent.offset(navigation_agent::proposed::PROBE_ENABLED).read_into(&mut tuple[2..3]);
    let dock_allowed = i32::from_le_bytes(bytes_at::<4>(
        model.offset(steering_flight_control_model::proposed::DOCK_ALLOWED.offset),
    ));
    tuple[3] = u8::from(dock_allowed != 0);
    let path = model.offset(steering_flight_control_model::PATH).read::<[u64; 2]>();
    tuple[4] = u8::from(path.is_some_and(|list| list[0] == list[1]));
    let timer =
        f64::from_le_bytes(bytes_at::<8>(model.offset(steering_flight_control_model::DOCK_NEXT_CHECK)));
    // The step skips the check while time <= timer (NaN: it checks).
    tuple[5] = u8::from(time.partial_cmp(&timer).is_none_or(|order| order.is_gt()));
    let mut dock = 0u64;
    if bank <= 1 {
        dock = u64::from_le_bytes(bytes_at::<8>(
            agent.offset(navigation_agent::DOCK_IDS + DOCK_ID_STRIDE * bank as usize),
        ));
    }
    let mut klass = c_api::world_key_none();
    let key = if dock != 0 { c_api::world_identity_key(dock, &mut klass) } else { 0 };
    tuple[8..16].copy_from_slice(&timer.to_le_bytes());
    tuple[16..24].copy_from_slice(&key.to_le_bytes());
    tuple[24..28].copy_from_slice(&klass.to_le_bytes());
    tuple[28] = u8::from(dock != 0);
    let changed = STATE.gates.lock.with_exclusive(|| {
        let rows = table.rows();
        let mut found = gate_find(&table, ship);
        if let Some(i) = found
            && rows[i].id.get() != id
        {
            // A new ship at a dead one's address.
            gate_erase(&table, i);
            found = None;
        }
        let fresh = found.is_none();
        let at = match found {
            Some(i) => i,
            None => {
                if avoid == 0 {
                    return false;
                }
                match gate_insert(&table, ship) {
                    Some(i) => i,
                    None => return false,
                }
            }
        };
        let entry = &rows[at];
        entry.id.set(id);
        entry.seen.set(gate::tick());
        if cheap {
            entry.cheap.set(entry.cheap.get() + 1);
        } else {
            entry.full.set(entry.full.get() + 1);
        }
        if !fresh && entry.tuple.get() == tuple {
            return false;
        }
        entry.tuple.set(tuple);
        inputs[..TUPLE_BYTES].copy_from_slice(&tuple);
        inputs[32..36].copy_from_slice(&dock_allowed.to_le_bytes());
        inputs[36] = u8::from(fresh);
        inputs[37] = u8::from(cheap);
        inputs[38] = bank as u8;
        inputs[40..48].copy_from_slice(&entry.full.get().to_le_bytes());
        inputs[48..56].copy_from_slice(&entry.cheap.get().to_le_bytes());
        if avoid == 0 {
            gate_erase(&table, at);
        }
        true
    });
    if changed {
        gate_row_write(ship, time, &inputs);
    }
}
