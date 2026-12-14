//! Players 2..N as X4 sees player 1: slots, input, camera, on foot (src/native/engine/players).
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Subfolders.
pub mod camera;
pub mod factions;
pub mod input;
pub mod inventory;
pub mod missions;
pub mod on_foot;
pub mod slots;

// Modules (one line each, sorted).
pub mod player_colours;
pub mod player_gone;
pub mod player_timer;
pub mod ui_reload_hold;
