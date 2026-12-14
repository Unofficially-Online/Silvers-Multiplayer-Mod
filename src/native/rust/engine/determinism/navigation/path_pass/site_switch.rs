//! Run's call of RunPass: the pins, our page with its jump to the pass, the call's two states and the switch between
//! them with every other thread held and none on its bytes, arming, the owned test, the restore and the gate's patch
//! view (C: ppass_pins, ppass_page_near, ppass_prepare, ppass_switch, ppass_arm, ppass_owned, ppass_restore,
//! ppass_overlaps, ppass_unpatch_copy).
use x4::data::{navigation_agent, pathing_manager};
use x4::hook::Code;
use x4::os::thread_id;
use x4::patch::{CodePage, write_code_checked};
use x4::thread::{CONTROL, Handle, sleep};
use x4::{Ordering, image, pin_ok};

use super::c_api;
use super::state::{STATE, stage_set};
use super::types::{CALL_BYTES, CALL_OPCODE, PAGE_BYTES, SWITCH_ATTEMPTS, call_at, run_pass_at};

/// RunPass's four pins: Run, RunPass whole, the per-agent sync, AssignAgentToBatch.
pub fn pins() -> bool {
    pin_ok(&pathing_manager::function::RUN)
        && pin_ok(&pathing_manager::proposed::pin::RUN_PASS_WHOLE)
        && pin_ok(&navigation_agent::proposed::pin::UPDATE_TAIL)
        && pin_ok(&pathing_manager::proposed::function::ASSIGN_AGENT_TO_BATCH)
}

/// The page lies within a rel32 of the call's end (C's strict `INT32_MIN < d < INT32_MAX`).
fn page_reaches(page: CodePage<PAGE_BYTES>) -> bool {
    let start = page.address_at(0).expect("page start").value() as i64;
    let d = start.wrapping_sub(call_at().offset(CALL_BYTES).value() as i64);
    d > i64::from(i32::MIN) && d < i64::from(i32::MAX)
}

/// The pass's entry (C's `(void *)ppass_run`: the shell's name of the Rust export).
fn run_code() -> Code {
    Code::from_c(c_api::run_entry().as_c().cast()).expect("ppass_run")
}

/// A page near the call that it reaches, int3 over it and the jump to the pass at its start, made execute-read
/// (C's ppass_page_near); None when none.
pub fn page_near() -> Option<CodePage<PAGE_BYTES>> {
    CodePage::<PAGE_BYTES>::near(&pathing_manager::site::RUN_CALL_RUN_PASS, |page| {
        page_reaches(page)
            && page.write(|code| code.fill_int3(0, PAGE_BYTES as u32) && code.jump(0, run_code()))
    })
}

/// The call's original bytes and ours (a call of the page's jump); false: not the pinned build's call of RunPass.
pub fn prepare() -> bool {
    let original = call_at().load_plain::<[u8; CALL_BYTES]>();
    STATE.original.set(original);
    let rel = i32::from_le_bytes([original[1], original[2], original[3], original[4]]);
    let target = call_at().offset(CALL_BYTES).value().wrapping_add(rel as isize as usize);
    if original[0] != CALL_OPCODE || target != run_pass_at().value() {
        return false;
    }
    let page = STATE.page.get().map_or(0, |page| page.as_c() as usize);
    let ours = (page as i64).wrapping_sub(call_at().offset(CALL_BYTES).value() as i64) as i32;
    let mut patched = [CALL_OPCODE; CALL_BYTES];
    patched[1..].copy_from_slice(&ours.to_le_bytes());
    STATE.patched.set(patched);
    true
}

/// Frozen thread `thread` stands outside the call's inner bytes; false when its registers are unreadable.
fn thread_clear(thread: Option<Handle>, at: u64) -> bool {
    let Some(context) = thread.and_then(|t| t.context(CONTROL)) else {
        return false;
    };
    let rip = context.rip();
    !(rip > at && rip < at + CALL_BYTES as u64)
}

/// The call from `from` to `to`, every other thread suspended and none on its bytes (it lies across two cache lines
/// on one of the builds, so no single locked write covers it); tried up to SWITCH_ATTEMPTS times.
fn switch(from: &[u8; CALL_BYTES], to: &[u8; CALL_BYTES]) -> bool {
    for _ in 0..SWITCH_ATTEMPTS {
        if !c_api::freeze() {
            return false;
        }
        let at = call_at();
        let clear =
            (0..c_api::frozen_count()).all(|t| thread_clear(c_api::frozen_thread(t), at.value() as u64));
        if !clear {
            c_api::thaw();
            sleep(1);
            continue;
        }
        let ok = at.load_plain::<[u8; CALL_BYTES]>() == *from && write_code_checked(at, to);
        c_api::thaw();
        return ok;
    }
    false
}

/// Not installed, or the call holds exactly ours.
pub fn owned() -> bool {
    !STATE.installed.is_set() || call_at().load_plain::<[u8; CALL_BYTES]>() == STATE.patched.get()
}

/// At the stop: X4's call back, only while the call still holds ours.
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    if !owned() {
        stage_set(c"restore_foreign");
        return;
    }
    if !switch(&STATE.patched.get(), &STATE.original.get()) {
        stage_set(c"stuck");
        return;
    }
    STATE.any.swap(0, Ordering::SeqCst);
    STATE.installed.set(false);
    STATE.restored.set(true);
    stage_set(c"restored");
}

/// The gate's state allows arming now: path_parallel installed, active, no frame issued, the UI thread.
fn state_allows() -> bool {
    c_api::ppar_installed()
        && c_api::stats_active() != 0
        && c_api::stats_issued() == 0
        && thread_id() == c_api::ui_thread()
}

/// With gate.path_parallel's fifth argument (1 own, 2 'check'), the UI thread before the first admitted frame: the
/// call ours; an armed module answers whether `mode` is the armed one.
pub fn arm(mode: i32) -> bool {
    if mode != 1 && mode != 2 {
        return false;
    }
    if STATE.installed.is_set() {
        return STATE.mode.get() == mode;
    }
    if !state_allows() {
        stage_set(c"state");
        return false;
    }
    if !pins() {
        stage_set(c"pins");
        return false;
    }
    if STATE.page.get().is_none() {
        STATE.page.set(page_near());
    }
    if STATE.page.get().is_none() || !prepare() {
        stage_set(c"call");
        return false;
    }
    STATE.mode.set(mode);
    STATE.any.swap(1, Ordering::SeqCst);
    if !switch(&STATE.original.get(), &STATE.patched.get()) {
        STATE.any.swap(0, Ordering::SeqCst);
        stage_set(c"busy");
        return false;
    }
    STATE.installed.set(true);
    STATE.restored.set(false);
    stage_set(c"armed");
    true
}

/// `bytes` bytes at `source` cover part of the call while the view is on.
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if STATE.any.load(Ordering::SeqCst) == 0 || image::base().is_null() || source == 0 || bytes == 0 {
        return false;
    }
    let at = call_at().value();
    source < at + CALL_BYTES && source.wrapping_add(bytes) > at
}

/// In the `bytes` bytes of `copy` (read from `source`), the part of the call that holds ours reads as X4's
/// original; `copy` is not touched when the view does not cover `source`.
pub fn unpatch_copy<'a>(source: usize, bytes: usize, copy: impl FnOnce() -> &'a mut [u8]) {
    if !overlaps(source, bytes) {
        return;
    }
    let at = call_at().value();
    let end = source.wrapping_add(bytes);
    let lo = source.saturating_sub(at);
    let hi = if at + CALL_BYTES > end { end - at } else { CALL_BYTES };
    let here = at + lo - source;
    let copy = copy();
    let part = &mut copy[here..here + hi - lo];
    if *part == STATE.patched.get()[lo..hi] {
        part.copy_from_slice(&STATE.original.get()[lo..hi]);
    }
}
