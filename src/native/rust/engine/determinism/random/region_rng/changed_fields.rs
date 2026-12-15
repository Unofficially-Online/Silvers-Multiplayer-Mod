//! The second DamageField snapshot of a Region::Move. The original guarded reads, pointer checks,
//! memo, overflow, and failed-walk behavior are common. Only a changed due time at the same vector
//! index and address needs a row. X4MP_REGION_DELTA=1 keeps only those time pairs. With 2, one read
//! feeds both copies, the full one decides, and any difference disables the shortcut.
//! The frame thread owns the scratch space. No call to X4 or the row writer until the walk succeeds.
use x4::{Address, Cell, Row, os};

use super::fields_walk;
use super::types::{FIELD_CAP, Field};

/// No partial result can escape. Bits refer to ordinals in the before snapshot, never to vector offsets.
const _: () = assert!(FIELD_CAP <= u8::BITS as usize);
/// Pair per changed field. A clear bit makes any previous pair inaccessible.
static TIMES: Cell<[[u64; 2]; FIELD_CAP]> = Cell::new([[0; 2]; FIELD_CAP]);

/// Session counters for the after snapshot.
#[derive(Default, Clone, Copy)]
struct Counts {
    /// 1 sparse, 2 verify, otherwise full.
    mode: u32,
    /// Full fields considered.
    fields: u64,
    /// Time pairs copied.
    pairs: u64,
    /// Completed comparisons.
    checked: u64,
    /// Different snapshots.
    bad: u64,
}

/// Reset when the region memo is flushed.
static COUNTS: Cell<Counts> = Cell::new(Counts { mode: 0, fields: 0, pairs: 0, checked: 0, bad: 0 });

/// Read exactly one digit and preserve the thread's last error.
pub fn arm() {
    let error = os::last_error();
    let mode = crate::determinism::step_checks::mode(c"X4MP_REGION_DELTA");
    os::set_last_error(error);
    COUNTS.set(Counts { mode, ..Counts::default() });
}

/// Bytes avoided by the sparse copy (potential in verify). Guarded reads are unchanged.
pub fn status(row: &mut Row<'_>) {
    let c = COUNTS.get();
    if c.mode == 0 {
        return;
    }
    let full = c.fields * size_of::<Field>() as u64;
    let sparse = c.pairs * size_of::<[u64; 2]>() as u64;
    row.uint("delta", c.mode);
    row.u64("delta_fields", c.fields);
    row.u64("delta_copied", c.pairs);
    row.u64("delta_bytes_saved", full - sparse);
    row.u64("delta_checked", c.checked);
    row.u64("delta_bad", c.bad);
}

/// Usually the same ordinal. On insertion, removal or a new field type, match by both index and pointer.
fn select(before: &[Field], ordinal: usize, after: &Field) -> Option<usize> {
    let same = |b: &Field| b.index == after.index && b.field == after.field;
    let slot = if before.get(ordinal).is_some_and(same) { ordinal } else { before.iter().position(same)? };
    (before[slot].due != after.due).then_some(slot)
}

/// Take a single guarded snapshot. When a memo prefix is invalidated the full walk restarts at zero.
fn snapshot(
    object: Address,
    before: &[Field],
    mut full: Option<&mut [Field; FIELD_CAP]>,
) -> Option<(u8, usize)> {
    let mut mask = 0u8;
    let mut count = 0;
    let ok = fields_walk::walk(object, &mut count, false, |i, after| {
        if i == 0 {
            mask = 0;
        }
        if let Some(out) = &mut full {
            out[i] = after;
        }
        if let Some(slot) = select(before, i, &after) {
            TIMES.set_at(slot, [after.last, after.due]);
            mask |= 1 << slot;
        }
    });
    ok.then_some((if count == 0 { 0 } else { mask }, count as usize))
}

/// Same byte accounting as delta_bytes_saved, with the old window still intact after a switch.
fn record(n: usize, mask: u8) {
    let bytes = n * size_of::<Field>() - mask.count_ones() as usize * size_of::<[u64; 2]>();
    crate::determinism::cut_rows::SC2.add(bytes as u64, 0);
}

/// Full snapshot including the independent reference search and publication in before order.
fn reference(
    object: Address,
    before: &[Field],
    mut c: Counts,
    emit: &mut impl FnMut(&Field, &Field),
) -> bool {
    let mut full = [Field::ZERO; FIELD_CAP];
    let verify = c.mode == 2 && c.bad == 0;
    let mut mask = 0u8;
    let mut count = 0;
    if verify {
        let Some((bits, n)) = snapshot(object, before, Some(&mut full)) else {
            return false;
        };
        mask = bits;
        count = n as u32;
        c.fields += n as u64;
        c.pairs += u64::from(bits.count_ones());
        record(n, bits);
        c.checked += 1;
    } else if !fields_walk::fields(object, &mut full, &mut count, false) {
        return false;
    }
    let mut equal = true;
    for (slot, prior) in before.iter().enumerate() {
        let found = full[..count as usize].iter().find(|a| a.field == prior.field && a.index == prior.index);
        let pass = found.filter(|a| a.due != prior.due);
        if verify {
            let times = (mask & (1 << slot) != 0).then(|| TIMES.at(slot));
            equal &= times == pass.map(|a| [a.last, a.due]);
        }
        if let Some(after) = pass {
            emit(prior, after);
        }
    }
    if verify {
        c.bad += u64::from(!equal);
        if !equal {
            crate::determinism::cut_rows::SC2.mode(0);
        }
        COUNTS.set(c);
    }
    true
}

/// Emit rows only after the entire after snapshot has succeeded. In fast mode there is no full
/// after buffer to initialize, and no search or publication for unchanged times.
pub fn passes(object: Address, before: &[Field], mut emit: impl FnMut(&Field, &Field)) -> bool {
    let mut c = COUNTS.get();
    let _timer = (c.mode != 0 && c.bad == 0).then(|| crate::determinism::cut_rows::SC2.sample());
    if c.mode != 1 || c.bad != 0 {
        return reference(object, before, c, &mut emit);
    }
    let Some((mut mask, n)) = snapshot(object, before, None) else {
        return false;
    };
    c.fields += n as u64;
    c.pairs += u64::from(mask.count_ones());
    record(n, mask);
    COUNTS.set(c);
    while mask != 0 {
        let slot = mask.trailing_zeros() as usize;
        let prior = &before[slot];
        let [last, due] = TIMES.at(slot);
        emit(prior, &Field { last, due, ..*prior });
        mask &= mask - 1;
    }
    true
}
