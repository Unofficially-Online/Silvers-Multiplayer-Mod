//! The admission: under X4's map lock (the caller holds it), the shared list's head moves to the session's next
//! slot over the run of free slots the load left; the slots it passes leave the free count.
use core::ffi::CStr;

use x4::data::id_registry;
use x4::{Address, Ordering};

use super::c_api::{counts_of, slot_generation, slot_used, slot_word};
use super::state::STATE;

/// The link word's high half: the next slot.
const NEXT_MASK: u64 = 0xffff_ffff_0000_0000;

/// C's join_ids_skip: Ok when the head is `want`; Err with the reason ("ids_run", "ids_target"), nothing changed.
pub fn skip_to(map: Address, want: u32) -> Result<(), &'static CStr> {
    let (head, free) = counts_of(map);
    let mut at = head;
    let mut n: u32 = 0;
    while at != 0 && at != want {
        let p = slot_word(map, at);
        if at > want || n >= free || p.is_null() || slot_used(map, at) {
            return Err(c"ids_run");
        }
        at = (p.load_plain::<u64>() >> 32) as u32;
        n += 1;
    }
    let first = slot_word(map, want);
    if at != want
        || first.is_null()
        || slot_used(map, want)
        || slot_generation(map, want) != 0
        || free < n.wrapping_add(1)
    {
        return Err(c"ids_target");
    }
    first.store_plain::<u64>(first.load_plain::<u64>() & NEXT_MASK); // no previous slot
    map.offset(id_registry::proposed::HEAD).store_plain::<u32>(want);
    map.offset(id_registry::proposed::FREE).store_plain::<u32>(free.wrapping_sub(n));
    STATE.skipped.store(i64::from(n), Ordering::Relaxed);
    Ok(())
}
