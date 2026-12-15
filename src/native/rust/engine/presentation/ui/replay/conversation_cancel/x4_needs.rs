//! The pinned conversation manager input handler and its three action IDs.

/// Dialog input handler on the supported reference build.
pub const DIALOG: u32 = x4::data::ui::proposed::function::DIALOG_ON_INPUT.rva;
/// Bytes covered by the complete handler pin.
pub const DIALOG_SIZE: u32 = 330;
/// The back action.
pub const BACK: i32 = 103;
/// The close action.
pub const CLOSE: i32 = 104;
/// The skip-line action.
pub const SKIP: i32 = 376;
