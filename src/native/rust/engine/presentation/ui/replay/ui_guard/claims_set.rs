//! Claims: replay families that capture in the guard's hook (docs/LOCKSTEP-REGISTRY.txt section 3). Each entry
//! holds at most one family's handler; a family claims at its arming, never an entry another family holds
//! (claim_taken) or one an armed family hooks itself (claim_covered).
use x4::state::CText;

use super::c_api::{self, ClaimHandler};
use super::state::STATE;
use super::types::MAX;

/// Entry `index` for `handler` (uiguard_claim): true when it is the handler's (now or already); false and
/// uiguard_claim_why when refused. The reason is not reset on success (as C).
pub fn set_claim(index: u32, handler: Option<ClaimHandler>) -> bool {
    let Some(handler) = handler else {
        STATE.claim_why.set(CText::of(c"claim_index"));
        return false;
    };
    if index >= c_api::guard_count() || index as usize >= MAX {
        STATE.claim_why.set(CText::of(c"claim_index"));
        return false;
    }
    let i = index as usize;
    if let Some(holder) = STATE.claim_by.at(i)
        && !core::ptr::fn_addr_eq(holder, handler)
    {
        STATE.claim_why.set(CText::of(c"claim_taken"));
        return false;
    }
    if c_api::families() & c_api::entry_covered(index) != 0 {
        STATE.claim_why.set(CText::of(c"claim_covered"));
        return false;
    }
    STATE.claim_by.set_at(i, Some(handler));
    STATE.claimed.set_at(i, 1);
    true
}

/// Every entry `handler` holds back to the guard; None: every claim (uiguard_unclaim).
pub fn clear_claims(handler: Option<ClaimHandler>) {
    for i in 0..MAX {
        let holds = match (handler, STATE.claim_by.at(i)) {
            (None, _) => true,
            (Some(handler), Some(holder)) => core::ptr::fn_addr_eq(holder, handler),
            (Some(_), None) => false,
        };
        if holds {
            STATE.claim_by.set_at(i, None);
            STATE.claimed.set_at(i, 0);
        }
    }
}
