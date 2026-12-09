//! The world census (C: session/world_hash.h): every saved and created object's state hashed into four roots
//! (topology, health, motion, timing) that every client's report carries, so a split in the simulated world
//! stops the session. Read-only. The tables, the SHA-256 streams, the record files and WORLD_STATIC rows stay C
//! (session/world_hash/c_kept.h) until the core offers them; this module reads the objects and runs captures.
//! On in every session (native_gate_world_hash_stride 1800, schema 'WORLD_IMPORTED_2', spread 900, record 8).
//! History: docs/native/history/world_hash.md
mod banks_read;
mod buffers_write;
mod c_api;
mod captures_compute;
mod classes_read;
mod lua_export;
mod motion_read;
mod objects_find;
mod objects_read;
mod rows_write;
mod state;
mod types;
mod watches_set;
