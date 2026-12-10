//! Leave: the gate stops before X4 ends the game (Quit, Exit to main menu), and the relay hears that a player left
//! (NGLEAVE) or is busy with a long step (NGBUSY). Always on in a session, no switch.
//! History: docs/native/history/leave.md
mod c_api;
mod end_latch;
mod module_read;
mod quit_verify;
mod relay_write;
mod state;
mod types;
