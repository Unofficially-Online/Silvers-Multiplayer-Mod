//! The in-place move: the appended real child goes back to the index of the stand-in it replaced, so the child
//! order is the build order whether or not the file was cached (C: sorder_move).
use x4::data::jolt_mutable_compound_shape::proposed::{SUB_SHAPE_COUNT, SUB_SHAPE_SIZE, SUB_SHAPES};
use x4::{Address, Ordering};

use super::c_api::{self, created};
use super::fail;
use super::state::STATE;
use super::types::{BOOT_ADMITTED, MAX_CHILDREN, MoveRow, RING};

/// One sub-shape entry of a compound, as plain bytes.
type SubShape = [u8; SUB_SHAPE_SIZE as usize];

/// Move the last of `count` sub-shapes back to `index` (the entries from `index` on up by one), then X4's bounds
/// update from `index`; counted and a row written. False (a failure) when the compound is unreadable or broken.
pub fn move_child(compound: Address, index: u32, bounds: impl FnOnce(u32, u32)) -> bool {
    let count = created::<u64>(compound.offset(SUB_SHAPE_COUNT));
    let subs = count.and_then(|_| created::<usize>(compound.offset(SUB_SHAPES))).map(Address::new);
    let (Some(count), Some(subs)) = (count, subs) else {
        return fail(c"compound");
    };
    if subs.is_null() || count == 0 || count > MAX_CHILDREN {
        return fail(c"compound");
    }
    if u64::from(index) + 1 >= count {
        return true; // already the last
    }
    let entry = |i: u64| subs.offset((i * u64::from(SUB_SHAPE_SIZE)) as usize);
    let last = entry(count - 1).load_plain::<SubShape>();
    shift_up(entry, u64::from(index), count - 1);
    entry(u64::from(index)).store_plain(last);
    bounds(index, (count - u64::from(index)) as u32);
    count_move(index, count);
    true
}

/// The entries `from..to` one place up, the highest first (C's memmove; declared: entry by entry, and only this
/// thread touches the compound while X4's apply runs).
fn shift_up(entry: impl Fn(u64) -> Address, from: u64, to: u64) {
    let mut i = to;
    while i > from {
        i -= 1;
        entry(i + 1).store_plain(entry(i).load_plain::<SubShape>());
    }
}

/// The move counted per frame and in total, and its row written.
fn count_move(index: u32, count: u64) {
    let counts = &STATE.counts;
    let issued = c_api::stats_issued();
    if counts.tick.get() != issued {
        counts.tick.set(issued);
        counts.frame_moves.set(0);
    }
    counts.moves.bump();
    counts.frame_moves.bump();
    if c_api::boot_phase() != BOOT_ADMITTED {
        counts.boot_moves.bump();
    }
    let at = STATE.rows.fetch_add(1, Ordering::SeqCst);
    let row = MoveRow { tick: issued, from: (count - 1) as u32, to: index, count: count as u32 };
    STATE.ring.set_at((at as u64 % RING as u64) as usize, row);
}
