//! transit= in the PILOT_INPUTS present row (ptran_status), one snprintf in C.
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;

/// " transit=<on>/<installed>/<notes>/<passes>/<effects>/<external>/<other>/<faults>".
pub fn status(row: &mut Row) {
    row.append_text(" transit=").append_int(c_api::on()).append_text("/").append_int(c_api::installed_c());
    for counter in [&STATE.notes, &STATE.passes, &STATE.effects, &STATE.external, &STATE.other, &STATE.faults]
    {
        row.append_text("/").append_i64(counter.load(Ordering::SeqCst));
    }
}
