//! The gate's small Lua methods: the check stride and turns, the fast reads, the stop, play mode, the unowned site
//! of a stop 3, the observer's losses and the view cache's slots. Their state stays C's (core/gate/state.h), the
//! other modules' counters are asked of C.
use x4::lua::Lua;
use x4::{CText, Row, float, image};

use super::c_api;
use super::memory_read::read_local;
use super::sites_swap::accept_ui;
use super::types::{VIEW_CURRENT_RVA, VIEW_PUBLISHED_RVA};

/// The largest stride gate.check_stride takes.
const STRIDE_MAX: f64 = 1_000_000.0;
/// The largest number of turns gate.check_turns takes.
const TURNS_MAX: f64 = 64.0;

/// A finite whole number.
fn whole(n: f64) -> bool {
    n.is_finite() && float::floor(n) == n
}

/// gate.check_stride(N), measurement only: the checks on every Nth tick (0 never), before the gate is used.
pub fn check_stride(lua: &mut Lua) -> i32 {
    let n = lua.number(1);
    let ok = c_api::used_c() == 0 && whole(n) && (0.0..=STRIDE_MAX).contains(&n);
    if ok {
        c_api::gate_check_stride.set(float::to_u32_c(n));
    }
    lua.push_flag(ok);
    1
}

/// gate.check_turns(N), 1..64: the heavy checks every Nth tick (the same again after a UI reload).
pub fn check_turns(lua: &mut Lua) -> i32 {
    let n = lua.number(1);
    let ok = whole(n)
        && (1.0..=TURNS_MAX).contains(&n)
        && (c_api::used_c() == 0 || n == f64::from(c_api::gate_check_turns.get()));
    if ok {
        c_api::gate_check_turns.set(float::to_u32_c(n));
    }
    lua.push_flag(ok);
    1
}

/// gate.fast_reads(): native_gate_fast_reads (read_local's guarded copy without the system call).
pub fn fast_reads(lua: &mut Lua) -> i32 {
    c_api::read_local_fast.set(1);
    lua.push_number(1.0);
    1
}

/// gate.stop: finish(1); 1 when X4's code came back.
pub fn stop(lua: &mut Lua) -> i32 {
    lua.push_number(f64::from(c_api::stop_c()));
    1
}

/// gate.play_mode(): native_gate_play_mode, before the boot.
pub fn play_mode(lua: &mut Lua) -> i32 {
    c_api::gate_play_mode.set(1);
    lua.push_number(1.0);
    1
}

/// gate.unowned(): the first owned-sites term that failed at a stop with reason 3, else nil.
pub fn unowned(lua: &mut Lua) -> i32 {
    match c_api::unowned_detail_c().bytes() {
        Some(text) => lua.push_text(text),
        None => lua.push_nil(),
    }
    1
}

/// gate.observer_status(): what the row tables lost, from any module (never a reason to stop).
pub fn observer_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 384];
    let (n, fits) = {
        let mut row = Row::begin(&mut out);
        row.append_text("play_mode=").append_int(c_api::gate_play_mode.get());
        row.append_text(" interrupt=").append_u64(c_api::interrupt_dropped_c());
        row.append_text(" step=").append_u64(c_api::interrupt_step_dropped_c());
        row.append_text(" nested=").append_u64(c_api::nested_action_dropped_c());
        row.append_text(" npc=").append_u64(c_api::npc_action_dropped_c());
        row.append_text(" radar=").append_u64(c_api::radar_dropped_c());
        row.append_text(" radar_unreadable=").append_u64(c_api::radar_unreadable_c());
        row.append_text(" bullet=").append_u64(c_api::bullet_dropped_c());
        row.append_text(" death=").append_u64(c_api::death_dropped_c());
        row.append_text(" shape=").append_u64(c_api::shape_lifetime_dropped_c());
        row.append_text(" contacts_truncated=").append_u64(c_api::gravidar_contacts_truncated_c());
        (row.len(), row.fits())
    };
    if n > 0 && fits {
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.view_slots(): the view cache's 'current' and 'published' slot indexes (diagnostic, read-only).
pub fn view_slots(lua: &mut Lua) -> i32 {
    let mut current = [0u8; 4];
    let mut published = [0u8; 4];
    if accept_ui()
        && read_local(image::address(VIEW_CURRENT_RVA), &mut current)
        && read_local(image::address(VIEW_PUBLISHED_RVA), &mut published)
    {
        let mut out = [0u8; 64];
        let n = {
            let mut row = Row::begin(&mut out);
            row.append_text("cur=").append_uint(u32::from_le_bytes(current));
            row.append_text(" pub=").append_uint(u32::from_le_bytes(published));
            row.len()
        };
        lua.push_text(&out[..n]);
    } else {
        lua.push_nil();
    }
    1
}

/// gate.radar_warm(): arms the radar warm-up on the UI thread (native_gate_radar_warm, radar_walk/c_kept_warm.h).
pub fn radar_warm(lua: &mut Lua) -> i32 {
    let armed = accept_ui() && c_api::radar_warm_arm_c() != 0;
    lua.push_number(f64::from(i32::from(armed)));
    1
}

/// gate.radar_warm_status(): the warm-up's status row (cut and marked when it does not fit), nil without one.
pub fn radar_warm_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let answer = c_api::radar_warm_status_c(out.as_mut_ptr().cast(), out.len());
    let name = CText::of(c"radar_warm_status");
    let n = c_api::status_done_c(name, out.as_mut_ptr().cast(), out.len(), answer);
    if n != 0 {
        lua.push_text(&out[..(n.max(0) as usize).min(out.len())]);
    } else {
        lua.push_nil();
    }
    1
}
