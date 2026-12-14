//! Indices and modes shared with the scope callers and the native tests.
/// Post-events depth on the frame thread.
pub const CAMERA: usize = 0;
/// Component cache builder depth on the frame thread.
pub const CACHE: usize = 1;
/// Render movement depth on the frame thread.
pub const RENDER: usize = 2;
/// Number of entries tracked together.
pub const HOOKS: usize = 3;
/// Query for the camera or render scope.
pub const VIEW_QUERY: usize = 0;
/// Query for the component cache scope.
pub const CACHE_QUERY: usize = 1;
/// Number of query counter sets.
pub const QUERIES: usize = 2;

/// Use fast answers with periodic verification.
pub const ON: i32 = 1;
/// Compare every fast answer with a stack walk.
pub const VERIFY: i32 = 2;
/// Require stack walks after a disagreement.
pub const WALK: i32 = 3;
/// Number of fast answers between checks in ordinary use.
pub const CHECK_EVERY: i64 = 256;
/// A walk that fills this many entries is treated as incomplete.
pub const TOP_FRAMES: usize = 62;

/// Bytes in the shared executable page.
pub const PAGE: usize = 4096;
/// Bytes reserved for each original and wrapper jump.
pub const STRIDE: u32 = 64;
/// Offset of the wrapper jump within its entry.
pub const STUB: u32 = 32;
/// Number of bytes replaced at the start of each function.
pub const PATCH: usize = 5;
