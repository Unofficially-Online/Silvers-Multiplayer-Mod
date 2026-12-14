//! The definitions rule 'events' reads: whether a unit's state machine takes events (a transition registers as
//! X4's Attach registers it), its first event types, kept in a hash by address under the SRW lock. A definition
//! does not change while it lives; {begin, end} tell it from a later one at the same address.
use core::sync::atomic::Ordering;

use x4::Address;

use super::state::STATE;
use super::types::{
    DEF_TYPES, DEFINITION_MAX, DEFINITIONS, Definition, LIST_MAX, Reading, STATE_TRANSITIONS, TRANSITION,
    TRANSITION_EVENTS, TRANSITION_TRIGGERS, TRIGGER_EVENT, UNIT_DEFINITION,
};

/// A definition's kept entry, or the reading alone when the table is full.
pub enum Entry {
    /// The table's entry.
    Kept(&'static Definition),
    /// Read, not kept.
    Spare(Reading),
}

impl Entry {
    /// Its state machine takes events.
    pub fn takes(&self) -> bool {
        match self {
            Entry::Kept(kept) => kept.takes.get() != 0,
            Entry::Spare(reading) => reading.takes,
        }
    }
}

/// A pointer-sized word at `at`.
fn word(at: usize) -> Option<usize> {
    Address::new(at).read::<usize>()
}

/// One transition's event types into the reading, as Attach registers them (TriggerAnimationEvent for a
/// transition with triggers, also when it lists no type of its own). None when unreadable.
fn note_types(reading: &mut Reading, first_type: usize, end_type: usize) -> Option<()> {
    let mut at = first_type;
    while at <= end_type {
        let event = if at < end_type { Address::new(at).read::<u32>()? } else { TRIGGER_EVENT };
        let count = reading.type_count as usize;
        let mut i = 0;
        while i < count && i < DEF_TYPES && reading.types[i] != event {
            i += 1;
        }
        if i == count {
            if count < DEF_TYPES {
                reading.types[count] = event;
            }
            reading.type_count = reading.type_count.wrapping_add(1);
        }
        at = at.wrapping_add(4);
    }
    Some(())
}

/// One state's transitions into the reading. None when unreadable.
fn note_state(reading: &mut Reading, state: usize, is_first: bool) -> Option<()> {
    if state == 0 {
        return None;
    }
    let first = word(state + STATE_TRANSITIONS)?;
    let last = word(state + STATE_TRANSITIONS + 8)?;
    if last < first || (last - first) % TRANSITION != 0 || (last - first) / TRANSITION > DEFINITION_MAX {
        return None;
    }
    if is_first {
        reading.first_key = Address::new(state).read::<u64>()?;
    }
    reading.states = reading.states.wrapping_add(1);
    // a transition without triggers seen in this state: Attach takes the first one at once
    let mut immediate = false;
    for transition in (first..last).step_by(TRANSITION) {
        let triggers = Address::new(transition + TRANSITION_TRIGGERS).read::<[usize; 2]>()?;
        let events = Address::new(transition + TRANSITION_EVENTS).read::<[usize; 2]>()?;
        let span = events[1].wrapping_sub(events[0]);
        if events[1] < events[0] || span % 4 != 0 || span / 4 > LIST_MAX {
            return None;
        }
        // As Attach walks a state: a transition with triggers registers, and so does every transition without
        // triggers after the state's first one.
        if triggers[0] == triggers[1] && !immediate {
            immediate = true;
            continue;
        }
        reading.takes = true;
        note_types(reading, events[0], events[1])?;
    }
    Some(())
}

/// Reads the definition at `definition`; None when unreadable (C: animc_definition_read).
pub fn read(definition: usize) -> Option<Reading> {
    let mut reading = Reading { definition, ..Reading::default() };
    if definition == 0 {
        return None;
    }
    let begin = word(definition)?;
    let end = word(definition + 8)?;
    if end < begin || (end - begin) / 8 > DEFINITION_MAX {
        return None;
    }
    reading.begin = begin;
    reading.end = end;
    for at in (begin..end).step_by(8) {
        note_state(&mut reading, word(at)?, at == begin)?;
    }
    Some(reading)
}

/// A definition's home slot in the table (C: animc_definition_slot).
pub fn slot(definition: usize) -> usize {
    (((definition as u64 >> 4).wrapping_mul(0x9e37_79b9_7f4a_7c15) >> 52) as usize) & (DEFINITIONS - 1)
}

/// The table's slots from `home` on, wrapping, each once.
fn probe(home: usize) -> impl Iterator<Item = usize> {
    (0..DEFINITIONS).map(move |n| (home + n) & (DEFINITIONS - 1))
}

/// A reading into a slot (C's `*d = read`: the counts from the reading).
pub fn store(entry: &Definition, reading: &Reading) {
    entry.definition.set(reading.definition);
    entry.begin.set(reading.begin);
    entry.end.set(reading.end);
    entry.first_key.set(reading.first_key);
    entry.states.set(reading.states);
    entry.type_count.set(reading.type_count);
    entry.types.set(reading.types);
    entry.owner_vt.set(reading.owner_vt);
    entry.takes.set(i32::from(reading.takes));
    entry.holds.store(reading.holds, Ordering::SeqCst);
    entry.passed.store(reading.passed, Ordering::SeqCst);
}

/// A slot's plain values (C's whole-struct copy).
pub fn load(entry: &Definition) -> Reading {
    Reading {
        definition: entry.definition.get(),
        begin: entry.begin.get(),
        end: entry.end.get(),
        first_key: entry.first_key.get(),
        states: entry.states.get(),
        type_count: entry.type_count.get(),
        types: entry.types.get(),
        owner_vt: entry.owner_vt.get(),
        takes: entry.takes.get() != 0,
        holds: entry.holds.load(Ordering::SeqCst),
        passed: entry.passed.load(Ordering::SeqCst),
    }
}

/// What the shared look found.
enum Look {
    /// The kept entry, the same definition.
    Same(usize),
    /// The kept entry of a freed definition at the same address.
    Moved(usize),
    /// Not kept.
    Absent,
}

/// The kept entry of a unit's definition: read and kept on the first ask, read again when {begin, end} moved.
/// None when unreadable; the table full, the reading alone (C: animc_definition_entry).
pub fn entry(unit: usize) -> Option<Entry> {
    if unit == 0 {
        return None;
    }
    let definition = word(unit + UNIT_DEFINITION)?;
    if definition == 0 {
        return None;
    }
    let now = Address::new(definition).read::<[usize; 2]>()?;
    let home = slot(definition);
    let look = STATE.definitions_lock.with_shared(|| {
        for i in probe(home) {
            let kept = &STATE.definitions[i];
            if kept.definition.get() == 0 {
                break;
            }
            if kept.definition.get() == definition {
                let same = kept.begin.get() == now[0] && kept.end.get() == now[1];
                return if same { Look::Same(i) } else { Look::Moved(i) };
            }
        }
        Look::Absent
    });
    match look {
        Look::Same(i) => Some(Entry::Kept(&STATE.definitions[i])),
        Look::Moved(i) => {
            // another definition at a freed one's address: read again, its counts from zero
            let reading = read(definition)?;
            let kept = &STATE.definitions[i];
            STATE.definitions_lock.with_exclusive(|| {
                if kept.definition.get() == definition {
                    store(kept, &reading);
                }
            });
            Some(Entry::Kept(kept))
        }
        Look::Absent => {
            let reading = read(definition)?;
            let kept = STATE.definitions_lock.with_exclusive(|| keep(home, definition, &reading));
            Some(match kept {
                Some(i) => Entry::Kept(&STATE.definitions[i]),
                None => Entry::Spare(reading),
            })
        }
    }
}

/// Under the exclusive lock: the slot that keeps `definition` (another thread's, or a free one filled now while
/// the table is below seven eighths); None when full.
fn keep(home: usize, definition: usize, reading: &Reading) -> Option<usize> {
    for i in probe(home) {
        let kept = &STATE.definitions[i];
        if kept.definition.get() == definition {
            // another thread kept it meanwhile
            return Some(i);
        }
        if kept.definition.get() == 0 {
            let count = STATE.definition_count.get() as usize;
            if count < DEFINITIONS - DEFINITIONS / 8 {
                store(kept, reading);
                let mut order = STATE.definition_order.get();
                order[count] = i as u16;
                STATE.definition_order.set(order);
                STATE.definition_count.set(count as u32 + 1);
                return Some(i);
            }
            return None;
        }
    }
    None
}
