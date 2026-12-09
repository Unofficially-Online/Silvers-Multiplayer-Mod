//! The module's own numbers and types: the native holds table, the map walk's bounds, X4's hold function.
use x4::Component;
use x4::c::Opaque;

/// Holds X4 took natively before the arming, at most (UIH_NATIVE).
pub const NATIVE: usize = 256;
/// The deepest node the arming's map walk visits (C's `depth > 48`).
pub const MAP_DEPTH: u32 = 48;
/// The most components the arming's map walk notes (C's `uih_native_count >= 4096`).
pub const MAP_MAX: u32 = 4096;

/// X4's hold function: (component, on) counts a hold on a temporary component (uih_keep_fn).
pub type KeepFn = extern "C" fn(Opaque, u8) -> u64;

/// A hold X4 took natively: the component and how many times (an entry of uih_held).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Held {
    /// The held component, NULL for a free entry.
    pub component: Option<Component>,
    /// How many holds X4 took on it.
    pub count: u32,
}

/// A free entry.
pub const FREE: Held = Held { component: None, count: 0 };
