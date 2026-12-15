//! One flag per completed write. Installation fails fast and removal always attempts every remaining row.
use x4::image;

use super::super::c_api;
use super::super::policy_thunks_write::site_ours;
use super::super::sites::forms_read::{self, DIRECT, ORIGINAL, POLICY};
use super::super::sites::page_slots;
use super::super::types::{CALLS, JUMPS, SITES, group};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES, LOADS};

/// Which end of a site transition is expected in the running image.
#[derive(Clone, Copy)]
enum Direction {
    /// Replace a native instruction.
    Install,
    /// Give back the instruction only while the replacement is still ours.
    Restore,
}

impl Direction {
    /// Apply a single four-byte displacement or seven-byte instruction through the shared CAS operation.
    fn change<const N: usize>(self, at: u32, native: [u8; N], patched: [u8; N]) -> bool {
        match self {
            Self::Install => c_api::compare_code(at, &native, &patched),
            Self::Restore => c_api::compare_code(at, &patched, &native),
        }
    }

    /// A policy site changes all seven bytes, a plain load changes its displacement only.
    fn load(self, i: u32, kind: i32) -> bool {
        let site = LOADS.at(i as usize);
        if kind == POLICY {
            let original = forms_read::original(i);
            return forms_read::policy_form(i).is_some_and(|code| self.change(site.rva, original, code));
        }
        let native = forms_read::disp_to(site.rva, image::address(page_slots::target(i)));
        let own = forms_read::disp_to(site.rva, page_slots::slot(i));
        self.change(site.rva + 3, native.to_ne_bytes(), own.to_ne_bytes())
    }

    /// Direct calls keep their opcode.
    fn call(self, i: u32) -> bool {
        let call = CALL_SITES.at(i as usize);
        let native = forms_read::rel_to(call.rva, image::address(call.target));
        let own = forms_read::rel_to(call.rva, forms_read::stub(i));
        self.change(call.rva + 1, native.to_ne_bytes(), own.to_ne_bytes())
    }

    /// Build the replacement before asking for the original bytes for this game build.
    fn jump(self, i: u32) -> bool {
        let Some(code) = forms_read::jump_form(i) else {
            return false;
        };
        self.change(JUMP_SITES.at(i as usize).rva, forms_read::jump_original(i), code)
    }
}

/// Record a row only when the write succeeded, leaving earlier flags available for rollback.
fn install_rows(group: u32) -> bool {
    for i in 0..SITES as u32 {
        if c_api::site_group(i) == group {
            if !Direction::Install.load(i, site_ours(i)) {
                return false;
            }
            c_api::set_site_done(i, 1);
        }
    }
    for i in 0..CALLS {
        if c_api::call_group(i) == group {
            if !Direction::Install.call(i) {
                return false;
            }
            c_api::set_call_done(i, 1);
        }
    }
    for i in 0..JUMPS {
        if c_api::jump_group(i) == group {
            if !Direction::Install.jump(i) {
                return false;
            }
            c_api::set_jump_done(i, 1);
        }
    }
    true
}

/// Finish the scene or effect handoff before publishing the group.
pub fn install_group(g: u32) -> i32 {
    if !install_rows(g) || (g == group::VIEW_SCENES && c_api::install_scenes() == 0) {
        return 0;
    }
    if g == group::EFFECTS {
        c_api::give_back_effects();
    }
    c_api::set_installed_groups(c_api::installed_groups() | (1 << g));
    c_api::set_patched(1);
    1
}

/// Restore the actual form found at a load regardless of the current policy switch.
fn restore_load(i: u32) -> bool {
    match forms_read::site_state(i) {
        ORIGINAL => true,
        kind @ (DIRECT | POLICY) => Direction::Restore.load(i, kind),
        _ => false,
    }
}

/// Already native rows also lose their flag. A foreign row stays marked for the next attempt.
pub fn remove_patches() -> i32 {
    let mut all = super::super::load_traffic::finish();
    for i in 0..SITES as u32 {
        if c_api::site_done(i) != 0 {
            if restore_load(i) {
                c_api::set_site_done(i, 0);
            } else {
                all = false;
            }
        }
    }
    for i in 0..CALLS {
        if c_api::call_done(i) != 0 {
            let state = forms_read::call_state(i);
            if state == ORIGINAL || (state == DIRECT && Direction::Restore.call(i)) {
                c_api::set_call_done(i, 0);
            } else {
                all = false;
            }
        }
    }
    for i in 0..JUMPS {
        if c_api::jump_done(i) != 0 {
            let state = forms_read::jump_state(i);
            if state == ORIGINAL || (state == DIRECT && Direction::Restore.jump(i)) {
                c_api::set_jump_done(i, 0);
            } else {
                all = false;
            }
        }
    }
    if c_api::remove_scenes() == 0 {
        all = false;
    }
    if all {
        c_api::set_installed_groups(0);
    }
    i32::from(all)
}
