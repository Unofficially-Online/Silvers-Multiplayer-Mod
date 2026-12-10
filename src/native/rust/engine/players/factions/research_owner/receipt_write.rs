//! The receipt's part: "RSCH_2:<slot>=<research count>.<hash>/<blueprint count>.<hash>;..." once a slot from 2
//! on has anything (the probe's frame).
use x4::Row;

use super::c_api;
use super::lists_read::{read, read_blueprints};
use super::state::STATE;
use super::types::LAST_SLOT;

/// The receipt into `out`; its length, 0 when none or when a slot did not fit whole (rsch_receipt).
pub fn receipt(out: &mut [u8]) -> usize {
    if !STATE.armed.is_set() || out.is_empty() {
        return 0;
    }
    out[0] = 0;
    let mut any = false;
    let mut k = 2;
    while k <= LAST_SLOT && !any {
        let (mut n, mut b, mut h) = (0, 0, 0);
        if !c_api::player(k).is_null()
            && ((read(k, &mut n, &mut h, &mut []) && n != 0)
                || (read_blueprints(k, &mut b, &mut h, &mut []) && b != 0))
        {
            any = true;
        }
        k += 1;
    }
    if !any {
        return 0;
    }
    let mut row = Row::begin(out);
    for k in 1..=LAST_SLOT {
        if c_api::player(k).is_null() {
            continue;
        }
        let (mut n, mut b, mut h, mut bh) = (0, 0, 0, 0);
        let readable = read(k, &mut n, &mut h, &mut []) && read_blueprints(k, &mut b, &mut bh, &mut []);
        row.append_text(if row.length() != 0 { ";" } else { "RSCH_2:" });
        row.append_uint(k);
        row.append_text("=");
        if readable {
            row.append_uint(n).append_text(".").append_hex64(h);
            row.append_text("/").append_uint(b).append_text(".").append_hex64(bh);
        } else {
            row.append_text("unreadable");
        }
        if !row.fits() {
            return 0; // every slot whole or no receipt
        }
    }
    row.length() as usize
}
