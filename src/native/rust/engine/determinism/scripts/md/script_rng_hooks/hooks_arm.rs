//! The script RNG's arming, once at boot before the load, on the UI thread. A loading-UI reload with the same
//! values is accepted. Key mode refuses the other script RNG writers (AI, interrupt, NPC RNG); the boot bit
//! refuses the boot RNG anchor (a keyed scope's restore would undo an anchor written inside it). A refusal after a
//! swap gives the entries back, and the ExecState_Run entry when this arm installed it.
use x4::{image, os};

use super::c_api;
use super::pins_verify::pins_verify;
use super::slots_swap::{slot_swap, slots_unswap};
use super::types::{
    BOOT_RNG_ANCHOR, CUE_HANDLER, CUE_SLOT, MASK_AI, MASK_ALL, MASK_MD, MODE_KEY, MODE_OBSERVE,
    OPTION_NATURAL, OPTION_TRACE, OPTION_UNMAPPED, OPTIONS, STACK_HANDLER, STACK_SLOT,
};

/// Arm the script RNG in `mode` for the `mask` kinds, `rows` and `options` (C's script_rng_arm): true when armed.
pub fn arm(mode: i32, mask: u32, rows: i32, options: u32) -> bool {
    let mode = if mode == MODE_KEY { MODE_KEY } else { MODE_OBSERVE };
    let rows = i32::from(rows != 0);
    if c_api::script_rng_armed() != 0 {
        return c_api::stats_active() != 0
            && c_api::script_rng_mode() == mode
            && c_api::script_rng_mask() == mask
            && c_api::script_rng_rows() == rows
            && c_api::script_rng_options() == options;
    }
    if c_api::stats_active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || os::thread_id() != c_api::ui_thread()
        || mask == 0
        || mask > MASK_ALL
        || mask & (MASK_AI | MASK_MD) == 0
        || options > OPTIONS
        || (options & (OPTION_NATURAL | OPTION_TRACE) != 0 && rows == 0)
        || (options & OPTION_UNMAPPED != 0 && mask & MASK_AI == 0)
    {
        return false;
    }
    if c_api::interrupt_installed() == 0
        || c_api::interrupt_event_installed() == 0
        || c_api::nested_action_installed() == 0
        || c_api::world_identity_installed() == 0
    {
        return false;
    }
    if mode == MODE_KEY
        && (c_api::ai_seeded() != 0
            || c_api::interrupt_seeded() != 0
            || c_api::boot_options() & BOOT_RNG_ANCHOR != 0)
    {
        return false;
    }
    if !pins_verify(mask) {
        return false;
    }
    let mut exec_owned = false;
    if c_api::npc_exec_installed() == 0 {
        if c_api::npc_exec_install() == 0 {
            return false;
        }
        exec_owned = true;
    }
    if mask & MASK_MD != 0 {
        let swapped = slot_swap(CUE_SLOT, image::address(CUE_HANDLER), c_api::cue_event_address());
        c_api::set_cue_installed(i32::from(swapped));
        if !swapped {
            return refuse(exec_owned);
        }
    }
    if mask & MASK_AI != 0 {
        let swapped = slot_swap(STACK_SLOT, image::address(STACK_HANDLER), c_api::stack_event_address());
        c_api::set_stack_installed(i32::from(swapped));
        if !swapped {
            return refuse(exec_owned);
        }
    }
    c_api::set_script_rng_mode(mode);
    c_api::set_script_rng_mask(mask);
    c_api::set_script_rng_rows(rows);
    c_api::set_script_rng_options(options);
    c_api::set_script_rng_exec_owned(i32::from(exec_owned));
    c_api::set_script_rng_armed(1);
    c_api::script_rng_cache_flush();
    c_api::script_rng_clock_start();
    c_api::script_rng_activate(1);
    true
}

/// A refused arm after the pins: the entries back, and the ExecState_Run entry when this arm installed it.
fn refuse(exec_owned: bool) -> bool {
    slots_unswap();
    if exec_owned {
        c_api::npc_exec_restore();
    }
    false
}
