//! The restore, when the pilot modules restore: X4's three game-plan handlers back into the vtable, the raise's
//! entry back to X4's first instruction.
use x4::patch;

use super::c_api;
use super::state::STATE;

/// X4's three handlers back into the vtable (udscr_plan_swap with ours and X4's): true when all three moved.
pub fn swap_plans_out() -> bool {
    c_api::swap_plans_back() != 0
}

/// The hooks out (udscr_restore).
pub fn restore() {
    if STATE.plan_installed.get() != 0 && swap_plans_out() {
        STATE.plan_installed.set(0);
    }
    if STATE.installed.get() != 0
        && patch::swap_block(c_api::image_base(), c_api::raise_rva(), &STATE.patched.get(), &c_api::head())
    {
        STATE.installed.set(0);
    }
}
