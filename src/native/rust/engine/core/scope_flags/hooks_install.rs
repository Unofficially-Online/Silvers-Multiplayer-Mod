//! Verify the three originals before preparing or publishing any entry.
use x4::patch::{self, CodePage, CodeWriter};
use x4::{Address, CText, image, os};

use super::c_api as c;
use super::hooks_restore::{Direction, rollback, switch};
use super::types::{CAMERA, HOOKS, ON, PAGE, QUERIES, STRIDE, STUB, VERIFY, WALK};
use super::x4_needs::{entry, pin};

/// Record an arm refusal for the status row.
fn refuse(stage: &'static core::ffi::CStr) -> bool {
    c::stage(CText::of(stage));
    false
}

/// Each entry must reach the page with more than one allocation unit of margin.
fn reachable(page: CodePage<PAGE>) -> bool {
    let base = page.address_at(0).expect("scope page");
    (0..HOOKS).all(|i| {
        let distance = patch::rel32(entry(i), base);
        distance > i64::from(i32::MIN) + 65536 && distance < i64::from(i32::MAX) - 65536
    })
}

/// Keep the near page for all subsequent sessions, including a retry after a protection failure.
fn prepare_page() -> Option<CodePage<PAGE>> {
    let page = c::page().or_else(|| {
        let page = CodePage::near(pin(CAMERA), reachable)?;
        c::keep_page(page);
        Some(page)
    })?;
    page.write(|code| (0..HOOKS).all(|i| write_entry(code, i))).then_some(page)
}

/// Lay out one original prefix and return jump, followed by the jump to its typed wrapper.
fn write_entry(code: &mut CodeWriter<PAGE>, index: usize) -> bool {
    let start = STRIDE * index as u32;
    let prefix = c::prefix(index);
    let resume = entry(index).offset(prefix.len());
    code.fill_int3(start, STRIDE)
        && code.trampoline(start, prefix, resume)
        && code.jump(start + STUB, c::wrapper(index))
}

/// The original trampoline exposed to C, including the test's direct page inspection.
pub fn stride(index: u32) -> Address {
    c::page_start().offset(STRIDE.wrapping_mul(index) as usize)
}

/// Publish the expected jumps, preserving pre-set original functions and the active-cache counters.
fn initialize(page: CodePage<PAGE>) {
    for i in 0..HOOKS {
        let base = page.address_at(STRIDE * i as u32).expect("scope stride");
        let target = base.offset(STUB as usize);
        c::set_patch(i, patch::jump_bytes(patch::rel32(entry(i), target)));
        if c::original(i).is_null() {
            c::set_original(i, base);
        }
        c::clear_depth(i);
        c::clear_entries(i);
    }
    for query in 0..QUERIES {
        c::clear_counts(query);
    }
    c::clear_failures();
    c::ready.set(0);
    c::restored.set(0);
    c::top_tries.set(0);
    c::clear_last();
}

/// Enable the fast answers only after every entry has changed successfully.
pub fn arm(mode: i32) -> bool {
    if !matches!(mode, ON | VERIFY) {
        return false;
    }
    if c::installed.get() != 0 {
        if c::mode.get() != WALK {
            c::mode.set(mode);
        }
        return true;
    }
    if c::running() == 0 || image::base().is_null() || os::thread_id() != c::ui_thread() {
        return refuse(c"state");
    }
    for i in 0..HOOKS {
        if !x4::pin_ok(pin(i)) || !c::matches(entry(i), c::prefix(i)) {
            c::pin_failed(pin(i).rva);
            return refuse(c"pins");
        }
    }
    let Some(page) = prepare_page() else {
        return refuse(c"page");
    };
    initialize(page);
    c::publish(1);
    for i in 0..HOOKS {
        if !switch(i, Direction::Install) {
            rollback(i);
            return refuse(c"busy");
        }
    }
    c::mode.set(mode);
    c::intact.set(1);
    c::installed.set(1);
    c::stage(CText::of(c"armed"));
    true
}
