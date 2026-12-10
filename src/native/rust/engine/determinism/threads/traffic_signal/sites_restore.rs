//! The stop: X4's calls back. The pages stay: a thread may stand in a stub, or behind it in SetEvent (C:
//! tsig_restore).
use x4::{CText, Ordering, image};

use super::c_api;
use super::site_install::switch;
use super::state::STATE;
use super::types::SITES;

/// Every site that is ours back to X4's, last site first; a site that is neither stays and the stage says
/// "restore_foreign".
pub fn restore() {
    if !STATE.installed.is_set() {
        return;
    }
    let (original, patched) = (STATE.original.get(), STATE.patched.get());
    let mut clean = true;
    for i in (0..SITES).rev() {
        let rva = c_api::site_rva(i);
        if image::bytes_are(rva, &original[i]) {
            continue;
        }
        if !image::bytes_are(rva, &patched[i]) || !switch(i, &patched[i], &original[i]) {
            clean = false;
        }
    }
    if !clean {
        STATE.stage.set(CText::of(c"restore_foreign"));
        STATE.intact.set(false);
        return;
    }
    STATE.any.swap(0, Ordering::SeqCst);
    STATE.installed.set(false);
    STATE.restored.set(true);
    STATE.stage.set(CText::of(c"restored"));
}
