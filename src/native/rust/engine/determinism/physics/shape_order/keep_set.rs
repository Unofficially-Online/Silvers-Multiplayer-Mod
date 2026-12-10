//! Keep: one more reference on each file the builder asked for, so the cache's collector never drops it and a
//! file loads once a session; only while X4's code keeps the layout keep relies on (C: sorder_keep,
//! sorder_keep_layout_ok).
use x4::data::collision_file_cache::proposed::pin::{
    BUILDER_FILE_REFERENCE, COLLECT_REFERENCE_TEST, LOOKUP_HIT_FILE,
};

use super::c_api::expected_bytes_at;
use super::state::STATE;
use super::types::{COLLECT_BYTES, FILE_NODE_BYTES, FILE_REF_BYTES};

/// native_gate_shape_keep, before or after arming: true when set (references already held stay) (C's
/// sorder_keep).
pub fn set_keep(on: bool) -> bool {
    if on && !layout_ok() {
        STATE.files.keep_on.set(false);
        return false;
    }
    STATE.files.keep_on.set(on);
    true
}

/// The collector's test, the lookup's node field and the builder's reference hold the running build's bytes
/// (C's sorder_keep_layout_ok).
pub fn layout_ok() -> bool {
    expected_bytes_at(COLLECT_REFERENCE_TEST.rva, &COLLECT_BYTES)
        && expected_bytes_at(LOOKUP_HIT_FILE.rva, &FILE_NODE_BYTES)
        && expected_bytes_at(BUILDER_FILE_REFERENCE.rva, &FILE_REF_BYTES)
}
