//! The join's call patches in X4's code: the joiner's two boot event pass calls aimed at the hold's thunk slot (from
//! the package's load to the admission), the keep-stamps hold's five PropagateCacheFlags calls (JOIN_WATCHPCF, each
//! site on its own), ATTN set's two PostEvent calls in SetAttention and the module update's call of JobEngine::Init;
//! each a call's rel32 swapped by one locked compare-and-swap, and back at the admission or the stop.
use x4::data::{
    component, event_source, event_system, game_class, game_modules, job_engine, universe_frame_update,
};
use x4::facts::{Function, Site};
use x4::thunk::Slot;
use x4::{Address, image, patch};

use super::c_api::CALL_OPCODE;
use super::state::STATE;

/// The boot event passes' thunk slot (C's JOIN_BOOTEV_THUNK; ATTN set's PostEvent calls share it).
pub const BOOTEV_SLOT: u32 = 80;

/// The keep-stamps hold's thunk slot (C's JOIN_PCF_THUNK).
pub const PCF_SLOT: u32 = 96;

/// The boot event pass calls, in Load and in the frame update (C's join_bootev_site).
pub const BOOTEV_SITES: [&Site; 2] = [
    &game_class::site::LOAD_PROCESS_DUE_EVENTS_CALL_SITE,
    &universe_frame_update::site::PROCESS_DUE_EVENTS_CALL_SITE,
];

/// PropagateCacheFlags' calls in FlushOrphanCacheData, BuildCache (children, attachments), Connect and the universe's
/// frame update (C's join_pcf_site, in its order).
pub const PCF_SITES: [&Site; 5] = [
    &component::site::FLUSH_ORPHAN_CACHE_DATA_PROPAGATE_CACHE_FLAGS_CALL_SITE,
    &component::site::BUILD_CACHE_CHILDREN_PROPAGATE_CACHE_FLAGS_CALL_SITE,
    &component::site::BUILD_CACHE_ATTACHMENTS_PROPAGATE_CACHE_FLAGS_CALL_SITE,
    &component::site::CONNECT_PROPAGATE_CACHE_FLAGS_CALL_SITE,
    &component::site::UNIVERSE_FRAME_UPDATE_PROPAGATE_CACHE_FLAGS_CALL_SITE,
];

/// SetAttention's two PostEvent calls (C's join_attn_post_site).
pub const ATTN_POST_SITES: [&Site; 2] = [
    &component::site::SET_ATTENTION_POST_EVENT_CALL_SITE_1,
    &component::site::SET_ATTENTION_POST_EVENT_CALL_SITE_2,
];

/// JobEngine::Init's thunk slot (C's JOIN_JOBINIT_THUNK).
pub const JOBINIT_SLOT: u32 = 64;

/// The module update's call of JobEngine::Init (C's JOIN_JOBINIT_SITE).
pub const JOBINIT_SITE: &Site = &game_modules::proposed::site::UPDATE_JOB_ENGINE_INIT_CALL_SITE;

/// The bytes of a `call rel32`.
const CALL_BYTES: usize = 5;

/// The cache line one swap stays inside (a rel32 that crosses it cannot be swapped by one compare-and-swap).
const LINE_BYTES: usize = 64;

/// C's join_rel_swap: the call's rel32 swapped from `expected` to `value` by one locked compare-and-swap (code
/// protection around it, the call flushed); false: it crosses a cache line, is refused or did not hold `expected`.
fn rel_swap(site: &Site, expected: i32, value: i32) -> bool {
    let call = image::address(site.rva);
    let rel = call.offset(1);
    if rel.value() % LINE_BYTES > LINE_BYTES - 4 {
        return false;
    }
    patch::swap_code_flushing::<u32>(rel, expected as u32, value as u32, call, CALL_BYTES)
}

/// The rel32 of the call at `site` when its bytes read and it is a `call rel32`.
fn call_rel(site: &Site) -> Option<i32> {
    let mut call = [0u8; CALL_BYTES];
    if !image::address(site.rva).read_into(&mut call) || call[0] != CALL_OPCODE {
        return None;
    }
    Some(i32::from_le_bytes([call[1], call[2], call[3], call[4]]))
}

/// The address just past the call at `site` (where its rel32 counts from).
fn call_end(site: &Site) -> Address {
    image::address(site.rva).offset(CALL_BYTES)
}

/// The rel32 from the end of the call at `site` to `target`, when it fits in 32 bits.
fn rel_to(site: &Site, target: Address) -> Option<i32> {
    i32::try_from((target.value() as isize).wrapping_sub(call_end(site).value() as isize)).ok()
}

/// Whether the call at `site` with rel32 `rel` calls X4's `function`.
fn calls(site: &Site, rel: i32, function: &Function) -> bool {
    call_end(site).value().wrapping_add(rel as isize as usize) == image::address(function.rva).value()
}

/// The thunk slot's code when the gate's page exists and the slot holds its recipe (C's `thunk &&
/// thunk_slot_ready(slot)`).
fn slot_code(offset: u32) -> Option<Address> {
    let slot = Slot::at(offset);
    let code = slot.code()?;
    slot.ready().then(|| code.address())
}

/// C's join_bootev_restore: each boot event pass call taken back to X4's ProcessDueEvents (a call that does not hold
/// the hold's rel32 stays marked).
pub fn bootev_restore() {
    for (i, site) in BOOTEV_SITES.iter().enumerate() {
        let mut installed = STATE.bootev_installed.get();
        if installed[i] != 0 && rel_swap(site, STATE.bootev_patched.get()[i], STATE.bootev_original.get()[i])
        {
            installed[i] = 0;
            STATE.bootev_installed.set(installed);
        }
    }
}

/// C's join_bootev_install: both boot event pass calls aimed at the hold's thunk slot; false (every swap taken
/// back) when the slot is not ready or a call is not X4's call of ProcessDueEvents.
pub fn bootev_install() -> bool {
    let Some(thunk) = slot_code(BOOTEV_SLOT) else {
        return false;
    };
    for (i, site) in BOOTEV_SITES.iter().enumerate() {
        if STATE.bootev_installed.get()[i] != 0 {
            continue;
        }
        if !bootev_install_one(i, site, thunk) {
            bootev_restore();
            return false;
        }
    }
    true
}

/// One boot event pass call aimed at the thunk at `thunk` and marked; false when it cannot be.
fn bootev_install_one(i: usize, site: &Site, thunk: Address) -> bool {
    let Some(rel) = call_rel(site) else {
        return false;
    };
    let Some(distance) =
        rel_to(site, thunk).filter(|_| calls(site, rel, &event_system::function::PROCESS_DUE_EVENTS))
    else {
        return false;
    };
    let (mut original, mut patched) = (STATE.bootev_original.get(), STATE.bootev_patched.get());
    original[i] = rel;
    patched[i] = distance;
    STATE.bootev_original.set(original);
    STATE.bootev_patched.set(patched);
    if !rel_swap(site, rel, distance) {
        return false;
    }
    let mut installed = STATE.bootev_installed.get();
    installed[i] = 1;
    STATE.bootev_installed.set(installed);
    true
}

/// C's join_pcf_restore: each PropagateCacheFlags call taken back (one that does not hold the hold's rel32 stays
/// marked).
pub fn pcf_restore() {
    for (i, site) in PCF_SITES.iter().enumerate() {
        let mut installed = STATE.pcf_installed.get();
        if installed[i] != 0 && rel_swap(site, STATE.pcf_patched.get()[i], STATE.pcf_original.get()[i]) {
            installed[i] = 0;
            STATE.pcf_installed.set(installed);
        }
    }
}

/// C's join_pcf_install: each PropagateCacheFlags call aimed at the hold's thunk slot on its own (a call that is not
/// X4's, or whose rel32 crosses a cache line, stays native); whether any site is taken (the mask of the sites).
pub fn pcf_install() -> bool {
    let Some(thunk) = slot_code(PCF_SLOT) else {
        return false;
    };
    for (i, site) in PCF_SITES.iter().enumerate() {
        if STATE.pcf_installed.get()[i] == 0 && pcf_install_one(i, site, thunk) {
            STATE.pcf_mask.set(STATE.pcf_mask.get() | 1 << i);
        }
    }
    STATE.pcf_mask.get() != 0
}

/// One PropagateCacheFlags call aimed at the thunk at `thunk` and marked; false when it stays native.
fn pcf_install_one(i: usize, site: &Site, thunk: Address) -> bool {
    let Some(rel) = call_rel(site) else {
        return false;
    };
    let Some(distance) =
        rel_to(site, thunk).filter(|_| calls(site, rel, &component::function::PROPAGATE_CACHE_FLAGS))
    else {
        return false;
    };
    let (mut original, mut patched) = (STATE.pcf_original.get(), STATE.pcf_patched.get());
    original[i] = rel;
    patched[i] = distance;
    STATE.pcf_original.set(original);
    STATE.pcf_patched.set(patched);
    if !rel_swap(site, rel, distance) {
        return false;
    }
    let mut installed = STATE.pcf_installed.get();
    installed[i] = 1;
    STATE.pcf_installed.set(installed);
    true
}

/// C's join_attn_post_swap_native: SetAttention's two PostEvent calls aimed at the boot event slot (`on`) or back to
/// PostEvent; on: false (the ones swapped so far taken back) when a call is not X4's call of PostEvent.
pub fn attn_post_swap(on: bool) -> bool {
    let Some(thunk) = slot_code(BOOTEV_SLOT) else {
        return false;
    };
    let post = image::address(event_source::function::POST_EVENT.rva);
    let mut native = [0i32; 2];
    let mut patched = [0i32; 2];
    for (i, site) in ATTN_POST_SITES.iter().enumerate() {
        let Some(to_thunk) = rel_to(site, thunk) else {
            return false;
        };
        // C's (int32_t) of the pointer difference: cut to 32 bits
        native[i] = (post.value() as isize).wrapping_sub(call_end(site).value() as isize) as i32;
        patched[i] = to_thunk;
    }
    if !on {
        let mut ok = true;
        for (i, site) in ATTN_POST_SITES.iter().enumerate() {
            ok &= rel_swap(site, patched[i], native[i]);
        }
        return ok;
    }
    for (i, site) in ATTN_POST_SITES.iter().enumerate() {
        if call_rel(site) != Some(native[i]) || !rel_swap(site, native[i], patched[i]) {
            for (k, back) in ATTN_POST_SITES.iter().enumerate().take(i) {
                let _ = rel_swap(back, patched[k], native[k]);
            }
            return false;
        }
    }
    true
}

/// C's join_jobinit_install: the module update's call of JobEngine::Init aimed at its thunk slot (true when it already
/// is); false when the slot is not ready, the call is not X4's call of Init or the swap is refused.
pub fn jobinit_install() -> bool {
    if STATE.jobinit_installed.get() != 0 {
        return true;
    }
    let Some(thunk) = slot_code(JOBINIT_SLOT) else {
        return false;
    };
    let Some(rel) =
        call_rel(JOBINIT_SITE).filter(|rel| calls(JOBINIT_SITE, *rel, &job_engine::proposed::function::INIT))
    else {
        return false;
    };
    let Some(distance) = rel_to(JOBINIT_SITE, thunk) else {
        return false;
    };
    STATE.jobinit_original.set(rel);
    STATE.jobinit_patched.set(distance);
    if !rel_swap(JOBINIT_SITE, rel, distance) {
        return false;
    }
    STATE.jobinit_installed.set(1);
    true
}

/// C's join_jobinit_restore: the call of JobEngine::Init taken back (it stays marked when it does not hold the
/// slot's rel32).
pub fn jobinit_restore() {
    if STATE.jobinit_installed.get() != 0
        && rel_swap(JOBINIT_SITE, STATE.jobinit_patched.get(), STATE.jobinit_original.get())
    {
        STATE.jobinit_installed.set(0);
    }
}
