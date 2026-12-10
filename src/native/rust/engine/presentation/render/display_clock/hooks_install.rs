//! The patches: X4's two vtable entries (effect draw, glow flicker) swapped to ours, and BeginThreadedRenderFrame's
//! call of SyncThreadGameTime through a stub on our own page to the main thread's draw (UI thread at arming).
use core::ffi::{c_int, c_uint};

use x4::data::{effect_object, frame, glow_render_param, timer};
use x4::patch::{self, CodePage};
use x4::{Address, image};

use super::c_api;
use super::state::STATE;
use super::types::{CALL_BYTES, PAGE_BYTES, USER_CLOCK};

/// A vtable entry of X4's from `want` to `put` (C's dclk_vt_swap): true when it holds `put`.
fn entry_swap(entry: Address, want: Address, put: Address) -> bool {
    let Some(was) = c_api::sample_read_address(entry) else {
        return false;
    };
    if was == put {
        return true;
    }
    if was != want {
        return false;
    }
    patch::swap_entry(entry, want, put)
}

/// The stub: `mov rax, target; jmp rax`.
fn stub_bytes(target: Address) -> [u8; 12] {
    let mut bytes = [0u8; 12];
    bytes[0] = 0x48;
    bytes[1] = 0xb8;
    bytes[2..10].copy_from_slice(&(target.value() as u64).to_le_bytes());
    bytes[10] = 0xff;
    bytes[11] = 0xe0;
    bytes
}

/// A page our stub fits on, within a rel32 call's reach of the patched site (C's dclk_alloc_page).
fn page_alloc() -> Option<CodePage<PAGE_BYTES>> {
    let site = image::address(frame::site::BEGIN_THREADED_RENDER_SYNC_CALL_SITE.rva).value() as i64;
    CodePage::near(&frame::site::BEGIN_THREADED_RENDER_SYNC_CALL_SITE, |page| {
        let distance = page.address_at(0).map_or(0, |start| start.value() as i64).wrapping_sub(site);
        distance > i64::from(i32::MIN / 2) && distance < i64::from(i32::MAX / 2)
    })
}

/// BeginThreadedRenderFrame's call of SyncThreadGameTime through our stub (`on`) or back (C's dclk_sites): true
/// when in the asked state.
fn sites(on: bool) -> bool {
    let patches = &STATE.patches;
    let site_rva = frame::site::BEGIN_THREADED_RENDER_SYNC_CALL_SITE.rva;
    if c_int::from(on) == patches.sites_installed.get() {
        return true;
    }
    if !on {
        if !c_api::view_cas_bytes(site_rva, &patches.site_now.get(), &patches.site_was.get()) {
            return false;
        }
        patches.sites_installed.set(0);
        return true;
    }
    let at = image::address(site_rva);
    if at.load_plain::<u8>() != 0xe8 {
        return false;
    }
    let rel = at.offset(1).load_plain::<i32>();
    if image::rel(site_rva + CALL_BYTES as u32, rel) != timer::function::SYNC_THREAD_GAME_TIME.rva {
        return false;
    }
    patches.site_was.set(at.load_plain::<[u8; CALL_BYTES]>());
    if patches.page.get().is_none() {
        patches.page.set(page_alloc());
    }
    let Some(page) = patches.page.get() else {
        return false;
    };
    let stub = stub_bytes(c_api::begin_sync_code());
    if !page.write(|w| w.fill_int3(0, PAGE_BYTES as u32) && w.copy(0, &stub)) {
        return false;
    }
    let start = page.address_at(0).expect("dclk_page");
    let distance = patch::rel32(at, start);
    let now = patch::call_bytes(distance);
    patches.site_now.set(now);
    if !c_api::view_cas_bytes(site_rva, &patches.site_was.get(), &now) {
        return false;
    }
    patches.sites_installed.set(1);
    true
}

/// X4's effect draw vtable entry (U::EffectObject's draw).
fn effect_entry() -> Address {
    image::address(effect_object::global::VTABLE.rva).offset(effect_object::proposed::slot::DRAW.offset())
}

/// X4's glow flicker vtable entry (XGfx::GlowRenderParam's).
fn glow_entry() -> Address {
    image::address(glow_render_param::global::VTABLE.rva).offset(glow_render_param::slot::FLICKER.offset())
}

/// X4's effect draw.
fn effect_draw() -> Address {
    image::address(effect_object::proposed::function::DRAW.rva)
}

/// X4's glow flicker draw.
fn glow_flicker() -> Address {
    image::address(glow_render_param::proposed::function::FLICKER.rva)
}

/// The effect draw slot held while any user wants it (C's fxc_draw_use): swapped in at the first user, put back
/// after the last. True when in the asked state.
pub fn draw_use(who: c_uint, on: bool) -> bool {
    let patches = &STATE.patches;
    let entry = effect_entry();
    let users = if on { patches.draw_users.get() | who } else { patches.draw_users.get() & !who };
    if users != 0 && c_api::draw_slot().is_null() {
        patches.draw_original.set(c_api::draw_at(effect_draw()));
        if !entry_swap(entry, effect_draw(), c_api::draw_counter_code()) {
            return false;
        }
        c_api::draw_slot_set(entry);
    } else if users == 0 && !c_api::draw_slot().is_null() {
        if !entry_swap(entry, c_api::draw_counter_code(), effect_draw()) {
            return false;
        }
        c_api::draw_slot_set(Address::NULL);
    }
    patches.draw_users.set(users);
    true
}

/// gate.display_clock(1) on, (0) off (C's dclk_arm): true as asked.
pub fn arm(on: bool) -> bool {
    let patches = &STATE.patches;
    let glow = glow_entry();
    if on {
        if STATE.mode.get() != 0 {
            return true;
        }
        if !draw_use(USER_CLOCK, true) {
            return false;
        }
        patches.glow_original.set(c_api::glow_at(glow_flicker()));
        if !entry_swap(glow, glow_flicker(), c_api::glow_wrapper_code()) {
            draw_use(USER_CLOCK, false);
            return false;
        }
        patches.glow_installed.set(1);
        if !sites(true) {
            entry_swap(glow, c_api::glow_wrapper_code(), glow_flicker());
            patches.glow_installed.set(0);
            draw_use(USER_CLOCK, false);
            return false;
        }
        STATE.frame.step_t.set(-1.0);
        STATE.frame.last.set(-1.0);
        STATE.main.last.set(-1.0);
        STATE.half_frame.store([0, 0]);
        STATE.mode.set(1);
        return true;
    }
    if STATE.mode.get() == 0 {
        return true;
    }
    STATE.mode.set(0);
    if patches.glow_installed.get() != 0 && entry_swap(glow, c_api::glow_wrapper_code(), glow_flicker()) {
        patches.glow_installed.set(0);
    }
    sites(false);
    draw_use(USER_CLOCK, false);
    patches.glow_installed.get() == 0
}
