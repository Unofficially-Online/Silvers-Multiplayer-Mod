//! Every live pass: the kill site and the stub as installed (pfbody_kill_intact).
use super::c_api;
use super::kill_install::{entry_code, site};
use super::state::STATE;
use super::types::{CALL_BYTES, KILL_STUB_OFFSET};

/// Our call at the site, X4's remaining bytes after it and our jump on the near page (pfbody_kill_intact).
pub fn intact() -> bool {
    if !STATE.kill_installed.is_set() {
        return false;
    }
    let Some(page) = c_api::slot_page() else { return false };
    let kill_bytes = STATE.kill_bytes.get();
    if site().load_plain::<[u8; CALL_BYTES]>() != STATE.kill_patched.get()
        || site().offset(CALL_BYTES).load_plain::<[u8; 3]>() != kill_bytes[CALL_BYTES..]
    {
        return false;
    }
    page.holds_jump(KILL_STUB_OFFSET, entry_code())
}
