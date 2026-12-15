//! Speak timer: an NPC speech line ends on its text timer, never on the local sound. The jne in SpeakNextLine that
//! sends a voiced line to the audio's path becomes two nops, and the jnc that lets a body's lipsync length replace
//! the duration becomes a jmp; both by a 16-bit compare-and-swap, checked every tick, taken back at the stop.
//! C: determinism/scripts/npc/speak_timer.h; card RESHAPE/inventory/port/cards/determinism-scripts-npc-speak_timer.md.
mod c_api;
mod duration;
mod lua_export;
mod pins_verify;
mod sites_arm;
mod sites_read;
mod sites_restore;
mod sites_verify;
mod sites_write;
mod state;
mod status_write;
mod types;
