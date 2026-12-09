//! The hooks in: on the UI replay's near page, per export a trampoline (X4's copied prefix and a jump back behind
//! it) and a jump to the export's wrapper; then each entry's jump by one 16-byte compare-and-swap, all of them or
//! none. The replay's pass keeps them in every tick and takes them out after the stop tick.
use x4::CText;
use x4::c::Opaque;
use x4::hook::Code;
use x4::patch;

use super::c_api;
use super::calls_filter as wrappers;
use super::hooks_restore::uninstall;
use super::hooks_verify::{entry_address, entry_holds, intact, stride};
use super::pins_verify::pins;
use super::scope_write::scope_leave;
use super::stage_set::{fail, wanted};
use super::state::STATE;
use super::types::{
    ENTRY_BYTES, HOOK_BUILD_PRICE_FACTOR, HOOK_PRICE_FACTOR, HOOKS, PAGE, STRIDE, STUB, Wrapper, WrapperFloat,
};

/// The wrapper X4 reaches through hook `hook`'s entry, in the order of the C table uitrade_defs (uitrade_wrappers).
fn wrapper(hook: u32) -> Code {
    let integer = |wrapper: Wrapper| Code::of(wrapper);
    match hook {
        0 => integer(wrappers::trade_rule),
        1 => integer(wrappers::buyable),
        2 => integer(wrappers::sellable),
        3 => integer(wrappers::buy_limit),
        4 => integer(wrappers::sell_limit),
        5 => integer(wrappers::clear_buy_limit),
        6 => integer(wrappers::clear_sell_limit),
        7 => integer(wrappers::add_ware),
        8 => integer(wrappers::remove_ware),
        HOOK_PRICE_FACTOR => Code::of(wrappers::price_factor as WrapperFloat),
        HOOK_BUILD_PRICE_FACTOR => Code::of(wrappers::build_price_factor as WrapperFloat),
        11 => integer(wrappers::build_method),
        12 => integer(wrappers::workforce),
        13 => integer(wrappers::supply_manual),
        14 => integer(wrappers::loop_reserve),
        15 => integer(wrappers::loop_reserve_clear),
        _ => integer(wrappers::production_offers),
    }
}

/// The trampolines and the entries' jumps; all of them or none (uitrade_install).
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    for hook in 0..HOOKS {
        if c_api::hook_entry_present(hook) == 0
            || !entry_holds(hook, c_api::hook_entry_original(hook).bytes())
        {
            return false;
        }
    }
    if STATE.page.get().is_null() {
        STATE.page.set(c_api::alloc_page());
        if STATE.page.get().is_null() {
            return false;
        }
    }
    let Some(page) = c_api::page() else {
        return false;
    };
    let written = page.write(|code| {
        let mut ok = code.fill_int3(0, PAGE as u32);
        for hook in 0..HOOKS {
            let offset = STRIDE * hook;
            let prefix = c_api::hook_entry_expected(hook);
            let resume = entry_address(hook).offset(prefix.bytes().len());
            ok &= code.trampoline(offset, prefix.bytes(), resume);
            ok &= code.jump(offset + STUB, wrapper(hook));
        }
        ok
    });
    if !written {
        return false;
    }
    for hook in 0..HOOKS {
        let mut trampolines = STATE.trampolines.get();
        if trampolines[hook as usize].is_null() {
            trampolines[hook as usize] = Opaque::of_value(stride(hook).value());
            STATE.trampolines.set(trampolines);
        }
        let rel = patch::rel32(entry_address(hook), stride(hook).offset(STUB as usize));
        if rel < i64::from(i32::MIN) || rel > i64::from(i32::MAX) {
            return false;
        }
        STATE.patched.set_at(hook as usize, patch::jump_bytes(rel));
    }
    STATE.restored.set(0);
    STATE.installed.set(1);
    for hook in 0..HOOKS {
        let original = c_api::hook_entry_original(hook);
        let patched = STATE.patched.at(hook as usize);
        let rva = c_api::hook_entry_rva(hook);
        if !patch::swap_block(c_api::image_base(), rva, &original.bytes()[..ENTRY_BYTES], &patched) {
            uninstall();
            STATE.installed.set(0);
            return false;
        }
    }
    true
}

/// The replay's pass on the frame thread (uirep_guard_pass): false = stop with the reason in uitrade_why_text
/// (uitrade_pass). A scope left open, the stop tick, the pins and the install, then the check.
pub fn pass(tick: u64) -> bool {
    if !wanted() {
        return true;
    }
    if STATE.scope.open.get() != 0 {
        scope_leave();
        return fail(c"ui_trade_scope_open");
    }
    if tick > c_api::pilot_stop() {
        if STATE.installed.get() != 0 {
            uninstall();
            if STATE.restored.get() == 0 {
                return fail(c"ui_trade_restore");
            }
            STATE.stage.set(CText::of(c"stopped"));
        }
        return true;
    }
    if STATE.installed.get() == 0 {
        if !pins() {
            return fail(c"ui_trade_pins");
        }
        if !install() {
            return fail(c"ui_trade_install");
        }
        STATE.stage.set(CText::of(c"live"));
        return true;
    }
    if !intact() {
        return fail(c"ui_trade_hook_lost");
    }
    true
}
