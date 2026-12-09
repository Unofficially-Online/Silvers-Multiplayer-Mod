//! The module's own numbers: the space music's mode, the walk's depth, the empty music id.
use x4::data::hash;

/// The music call's mode for a space's music, as Player::vfunc113 starts it (C: LAUD_MODE_SPACE).
pub const MODE_SPACE: u32 = 2;
/// Parents the space-music walk climbs at most (C: LAUD_DEPTH).
pub const WALK_DEPTH: u32 = 16;
/// The music id of no music: X4's FNV hash of nothing (C: LAUD_EMPTY).
pub const MUSIC_EMPTY: u64 = hash::proposed::FNV_OFFSET_BASIS as u64;
/// The collect sound's name, as X4 hashes it.
pub const COLLECT_SOUND_NAME: &[u8] = b"collect_drop";
