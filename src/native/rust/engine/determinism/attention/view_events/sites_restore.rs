//! At the stop: events pass again, and X4's four calls are put back (C's vev_restore). The sites stay ours when
//! a call cannot be put back; the filter then passes everything through.
use core::sync::atomic::Ordering;

use super::c_api;
use super::state::STATE;
use super::types::KINDS;

/// Stop dropping and put X4's calls back; installed stays set unless all four came back.
pub fn sites_restore() {
    STATE.on.swap(0, Ordering::SeqCst);
    if !STATE.installed.is_set() {
        return;
    }
    let back = (0..KINDS).filter(|&kind| c_api::site_uninstall(kind)).count();
    if back == KINDS {
        STATE.installed.set(false);
    }
}
