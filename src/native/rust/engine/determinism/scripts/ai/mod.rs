//! X4's AI interpreter calls. Fixture scripts can use an actor-keyed random stream. The optional
//! provenance check lets the NPC observer recognise the dispatch that actually entered the interpreter.
//! History in docs/native/history/ai.md.
mod c_api;
mod entry_install;
mod lua_export;
mod origin_track;
mod owners_find;
mod runs_execute;
mod runs_observe;
mod scripts_read;
mod state;
mod types;
mod x4_needs;
