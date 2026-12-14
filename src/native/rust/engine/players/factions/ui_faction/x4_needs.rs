//! Notification settings shared by all clients. Both pins cover the manager and flag layout.
use x4::CText;

use super::types::Pin;

/// The address of the global tree manager pointer in the base build.
pub const NOTIFICATION_MANAGER: u32 = 0x6cf1790;
/// Offset of the enabled and explicitly set flag pair pointer within a node.
pub const FLAGS: usize = 0xf0;

/// A notification function pinned to its complete base-build byte range.
pub const SET_NOTIFICATION: Pin = Pin {
    rva: 0x1b8830,
    size: 0xbd,
    sha: CText::of(c"cb660b25c80c096576a50048655aae8d6d64d94be6841e1e41246ef34c7e836e"),
};

/// A notification function pinned to its complete base-build byte range.
pub const LIST_NOTIFICATIONS: Pin = Pin {
    rva: 0x156620,
    size: 0xaf,
    sha: CText::of(c"cd61c3097831f638d3f21a18fb2fe1ee54cc25017535b126e589094bf9daadff"),
};
