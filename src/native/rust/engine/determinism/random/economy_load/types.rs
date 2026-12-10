//! Economy load's constants (C: determinism/random/economy_load/types.h).
use x4::c::Opaque;

/// The key's domain, the ASCII text "X4LECONO" (C's ECO_DOMAIN).
pub const DOMAIN: u64 = 0x5834_4c45_434f_4e4f;
/// The owner of a container without a saved ID, "\x7fECOUNMP" (C's ECO_UNMAPPED).
pub const UNMAPPED: u64 = 0x7f45_434f_554e_4d50;
/// The stub's bytes on the page (C's ECO_STUB).
pub const STUB: u32 = 0x20;
/// eco_state's answer: the site calls X4's schedule.
pub const SITE_ORIGINAL: i32 = 0;
/// eco_state's answer: the site calls our page.
pub const SITE_OURS: i32 = 1;

/// X4's schedule (container, last run) or a test's stand-in (C's eco_schedule_fn).
pub type ScheduleFn = extern "C" fn(Opaque, f64);
/// A test's thread word (C's eco_word_fn).
pub type WordFn = extern "C" fn() -> *mut u64;
