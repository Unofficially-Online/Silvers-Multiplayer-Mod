//! Input feedback: X4's notice of an input shows only on the screen of the player whose input it is. Every client
//! replays every player's inputs, so one player's key showed its ticker or HUD line everywhere. X4's feedback
//! worker jumps here: on the input's own client it runs as it came, elsewhere without the text; never a voice line
//! in a session. The page, the worker's entry and its return-address walk stay C (c_kept.h).
//! History: docs/native/history/input_feedback.md.
mod c_api;
mod hook_restore;
mod owner_find;
mod pins_verify;
mod rows_write;
mod state;
mod status_write;
mod types;
mod worker_apply;
