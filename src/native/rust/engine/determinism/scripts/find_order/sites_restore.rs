//! The restore at the stop: both of X4's calls back (main thread).
use x4::Ordering;

use super::c_api;
use super::state::STATE;

/// X4's calls back, the range site first; `restored` when both are back. C's find_order_restore.
pub fn restore() {
    let install = &STATE.install;
    if install.armed.get() == 0 {
        return;
    }
    install.active.swap(0, Ordering::SeqCst);
    if install.space_installed.get() != 0
        && c_api::space_swap(install.space_patched_rel.get(), install.space_original_rel.get())
    {
        install.space_installed.set(0);
    }
    if install.installed.get() != 0 && c_api::swap(install.patched_rel.get(), install.original_rel.get()) {
        install.installed.set(0);
    }
    install.restored.set(i32::from(install.installed.get() == 0 && install.space_installed.get() == 0));
}
