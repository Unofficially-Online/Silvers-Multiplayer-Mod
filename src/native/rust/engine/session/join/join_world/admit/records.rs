//! Additional table layouts shared with C by the admissions.

/// One IDS entry, sorted by portable ID before applying a package.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct IdRecord {
    /// ID in this instance of the universe.
    pub runtime: u64,
    /// ID carried between instances.
    pub portable: u64,
    /// Identity class.
    pub klass: u32,
    /// Reserved word.
    pub pad: u32,
}

// Extra, ExtraGroup and PathNode live in the module's records.rs: the shell writes their C typedefs from there.
pub use super::super::records::{Extra, ExtraGroup, PathNode};
