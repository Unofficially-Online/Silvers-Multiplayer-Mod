//! gate.ui_exports('observe'|'block') (ux_arm, ux_arm_using; the UI thread, before the snapshot load, whose new UI
//! Lua state resolves the FFI symbols again): every named export that is not a query, lies in code and is not the
//! userdata view's own entry gets a stub on our page, and its table entry the stub's RVA.
use x4::{Address, Ordering, os, patch};

use super::c_api;
use super::entries_restore::restore;
use super::names_filter::{is_query, is_user_data};
use super::state::{STATE, set_stage};
use super::types::{IMAGE_BYTES, KINDS, MAX, MODE_BLOCK, MODE_OBSERVE, PAGE_BYTES};

/// Zero marks, kinds, refusal and capture counters and the capture queue (the arming's start).
fn clear_marks() {
    STATE.block.fill(0);
    STATE.kinds.fill([0; KINDS + 1]);
    for counter in [&STATE.blocked, &STATE.captured, &STATE.unportable, &STATE.too_long, &STATE.queue_full] {
        counter.store(0, Ordering::SeqCst);
    }
    STATE.queue_head.set(0);
    STATE.queue_tail.set(0);
}

/// The exports to redirect, from the image's export directory, into slot / original / name / target; their
/// number, None when the arming stops (stage names or capacity).
fn find_exports(base: Address, size: usize, directory: &c_api::Directory) -> Option<u32> {
    let mut n = 0u32;
    for i in 0..directory.count as usize {
        let name_rva = directory.names.offset(4 * i).load_plain::<u32>();
        // C's `||`: the ordinal is read only when the name lies inside
        if u64::from(name_rva) >= size as u64 {
            set_stage(c"names");
            return None;
        }
        let ordinal = directory.ordinals.offset(2 * i).load_plain::<u16>();
        if u32::from(ordinal) >= directory.functions_count {
            set_stage(c"names");
            return None;
        }
        let name = base.offset(name_rva as usize);
        let rva = directory.functions.offset(4 * usize::from(ordinal)).load_plain::<u32>();
        if is_query(name) || rva == 0 || rva as usize >= size || c_api::code_rva(base, rva) == 0 {
            continue;
        }
        if is_user_data(name) {
            continue; // the userdata view's own entry (session/userdata.h)
        }
        if n as usize >= MAX {
            set_stage(c"capacity");
            return None;
        }
        let at = n as usize;
        STATE.slot.set_at(at, u32::from(ordinal));
        STATE.original.set_at(at, rva);
        STATE.name.set_at(at, c_api::text_at(name));
        STATE.target.set_at(at, c_api::opaque_at(base.offset(rva as usize)));
        n += 1;
    }
    Some(n)
}

/// Our page with the common handler and `n` stubs, executable, flushed and with its unwind entry; false when the
/// arming stops (stage page or unwind).
fn write_page(base: Address, size: usize, n: u32) -> bool {
    if STATE.page.get().value() == 0 {
        STATE.page.set(c_api::alloc_page(base, size));
    }
    let page = STATE.page.get();
    if page.value() == 0 || patch::protect_code(page, PAGE_BYTES, patch::PAGE_READWRITE).is_none() {
        set_stage(c"page");
        return false;
    }
    c_api::write_code(page, n);
    if patch::protect_code(page, PAGE_BYTES, patch::PAGE_EXECUTE_READ).is_none() {
        set_stage(c"page");
        return false;
    }
    patch::flush_code(page, PAGE_BYTES);
    if c_api::unwind(page) == 0 {
        set_stage(c"unwind");
        return false;
    }
    true
}

/// Arms over the image at `base` of `size` bytes (ux_arm_using; tests pass a fake image): 1 armed or already.
pub fn arm_using(base: Address, size: usize) -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    clear_marks();
    let Some(directory) = c_api::directory(base, size) else {
        set_stage(c"directory");
        return false;
    };
    let Some(n) = find_exports(base, size, &directory) else {
        return false;
    };
    if !write_page(base, size, n) {
        return false;
    }
    STATE.functions.set(directory.functions);
    STATE.count.set(n);
    for i in 0..n {
        let entry = c_api::entry_of(i);
        if entry.load_plain::<u32>() != STATE.original.at(i as usize)
            || c_api::set_entry(entry, c_api::stub_rva(i, base)) == 0
        {
            STATE.installed.set(1);
            STATE.count.set(i);
            restore();
            set_stage(c"patch");
            return false;
        }
    }
    STATE.installed.set(1);
    STATE.restored.set(0);
    set_stage(c"armed");
    true
}

/// gate.ui_exports(mode): MODE_OBSERVE or MODE_BLOCK; already armed answers whether in that mode while a session
/// runs. The mode is kept BEFORE the state check, as in C.
pub fn arm(mode: i32) -> bool {
    if mode != MODE_OBSERVE && mode != MODE_BLOCK {
        set_stage(c"mode");
        return false;
    }
    if STATE.installed.get() != 0 {
        return c_api::active() != 0 && STATE.mode.get() == mode;
    }
    STATE.mode.set(mode);
    if c_api::active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::issued() != 0
        || os::thread_id() != c_api::ui_thread()
    {
        set_stage(c"state");
        return false;
    }
    arm_using(c_api::image_base(), IMAGE_BYTES)
}
