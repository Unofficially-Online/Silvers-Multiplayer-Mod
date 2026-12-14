//! The picks' stores back as X4 had them.
use super::c_api;
use super::state::STATE;
use super::types::PICKS;

/// Every store back; the cell cleared only when all four went back (ffig_picks_uninstall).
pub fn picks_restore() -> bool {
    if !STATE.picks_installed.is_set() {
        return true;
    }
    let (stores, patched) = (STATE.pick_store.get(), STATE.pick_patched.get());
    let mut all = true;
    for (i, pick) in PICKS.iter().enumerate() {
        all &= c_api::patch(pick.store.rva, &patched[i], &stores[i]);
    }
    if all {
        STATE.picks_installed.set(false);
        STATE.pick_cell.set(x4::Address::NULL);
    }
    all
}
