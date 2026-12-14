//! NPC speech: the speaker table and the five observers of X4's speech path (SpeakNextLine, the speech request
//! entry, OnSpeakFinished, the audio length store, the audio-finished test). Speech time (on in every session)
//! routes every eligible voiced line through X4's own deadline check, so it ends at start + duration on the game
//! clock on every client; the rest are trace rows for traced NPC requests.
//! C: determinism/scripts/npc/npc_speak.h .. npc_deadline.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_speak.md.
mod c_api;
mod deadline_route;
mod enqueue_install;
mod enqueue_observe;
mod finish_install;
mod finish_observe;
mod lua_export;
mod ready_observe;
mod speak_data_read;
mod speak_enter;
mod speak_install;
mod speak_observe;
mod speakers_find;
mod speech_time_arm;
mod speech_time_route;
mod state;
mod time_status_write;
mod types;
