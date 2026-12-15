//! field_fill's call table (C's rc_fill_calls_t): X4's record position, the pending tree's emplace, new node and
//! construct, sized delete, entry refresh and resource area. The caller takes one snapshot of all seven. The
//! record itself sits in the module's types.rs, where the shell generator reads it.
use x4::data::{region, region_entry, region_record, std};

use super::super::c_api::test_fill_calls;
pub use super::super::types::FillCalls;

impl FillCalls {
    /// The table now: the test's (rc_fill_test) or X4's functions (C's rc_fill_calls()).
    pub fn now() -> Self {
        if let Some(calls) = test_fill_calls() {
            return calls;
        }
        Self {
            position: region_record::proposed::pin::GET_POSITION.entry().as_c_fn(),
            emplace: std::proposed::function::TREE_EMPLACE_HINT.entry().as_c_fn(),
            node: std::proposed::function::TREE_NEW_NODE.entry().as_c_fn(),
            construct: std::proposed::pin::TREE_CONSTRUCT_VALUE.entry().as_c_fn(),
            release: std::proposed::pin::FREE_NODE.entry().as_c_fn(),
            refresh: region_entry::proposed::function::REFRESH.entry().as_c_fn(),
            area: region::proposed::function::GET_RESOURCE_AREA.entry().as_c_fn(),
        }
    }
}
