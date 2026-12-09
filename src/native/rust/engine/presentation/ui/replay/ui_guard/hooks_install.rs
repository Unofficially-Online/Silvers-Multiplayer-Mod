//! The install at the replay's first pass: our code's region written (kept C: ui_guard/c_kept.h), each entry's
//! trampoline and jump noted, then every wanted entry's first five bytes swapped for our jump by
//! compare-and-swap.
use x4::c::Opaque;
use x4::image;
use x4::state::CText;

use super::c_api;
use super::entries_filter::is_wanted;
use super::hooks_restore::restore_entries;
use super::pins_verify::verify_bytes;
use super::state::STATE;
use super::types::{FILL_INT3, JUMP_BYTES, JUMP_OPCODE, STUB};

/// The region writer's answer when the unwind entry was refused (ui_guard/c_kept.h uiguard_region_write).
const REGION_UNWIND_REFUSED: i32 = -1;

/// Our jumps into every wanted entry (uiguard_install): false when an entry's bytes are not X4's, the region
/// cannot be written, or a swap fails (then every swap is undone).
pub fn install_entries() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    let base = c_api::image_base();
    let count = c_api::guard_count();
    for i in 0..count {
        if is_wanted(i)
            && !verify_bytes(
                image::address_in(base, c_api::entry_rva(i)),
                c_api::entry_bytes(i),
                usize::from(c_api::entry_prefix(i)),
            )
        {
            return false;
        }
    }
    match c_api::region_write(FILL_INT3) {
        1 => {}
        REGION_UNWIND_REFUSED => {
            STATE.stage.set(CText::of(c"unwind"));
            return false;
        }
        _ => return false,
    }
    for i in 0..count {
        let stride = c_api::stride(i);
        STATE.tramp.set_at(i as usize, Opaque::of_value(stride.value()));
        let entry_end = image::address_in(base, c_api::entry_rva(i)).offset(JUMP_BYTES);
        // C's (int32_t)((intptr_t)stub - (intptr_t)entry_end): the low 32 bits of the distance
        let rel = (stride.offset(STUB).value() as i64).wrapping_sub(entry_end.value() as i64) as i32;
        let mut jump = [JUMP_OPCODE, 0, 0, 0, 0];
        jump[1..].copy_from_slice(&rel.to_le_bytes());
        STATE.patched.set_at(i as usize, jump);
    }
    STATE.restored.set(0);
    STATE.installed.set(1);
    STATE.live.set(1);
    for i in 0..count {
        if !is_wanted(i) {
            continue;
        }
        if c_api::swap(c_api::entry_rva(i), c_api::entry_bytes(i), c_api::patched_bytes(i)) == 0 {
            restore_entries();
            STATE.installed.set(0);
            STATE.live.set(0);
            return false;
        }
        STATE.on.set_at(i as usize, 1);
    }
    true
}
