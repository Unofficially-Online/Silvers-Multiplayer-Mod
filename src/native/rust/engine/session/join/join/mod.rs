//! Join: hot join. The running clients write a join save and a package at a step T; a joiner loads both and at its
//! admission writes the session's state back. In Rust so far: PORD, the joiner's drop of the Path orders its load
//! queued in X4's pathing manager (and the count of the session's at T); the shape refresh and hold around T (every
//! compound from the poses of T through T+1); the joiner's ID map, the import observer and the package refusals; the
//! saver's Lua state and the joiner's handover; the context and cue keys and their caches; the module audit and the
//! CUEI capture; the saver's AI, MD, identity and gone-row capture; the file read, write and hash; the raw save's
//! gzip and delete; the package's writer thread (its start, its work, the step boundary's take); the portable
//! digest and the package's bytes; the package's read (hashes, sections, the records' order and shapes); the
//! boot event hold's classes and walk, the due checks by EVQT and ATTN set's drop; the call patches of the boot event
//! passes, the keep-stamps hold and ATTN set (install and restore); the kept boot events' repost and
//! the joiner's holds; the admission's AI contexts, timed wakes, wake vectors and MD heap; the deflate level of one
//! save call and this thread's X4 block. Kept C: join_load, the refusal notes, CUEI's int3 at the table clear, the
//! writer's job (it holds the tables by value), X4's save call (MSVC strings, __try / __finally), the boot event
//! pass's thunk target and stand-in, and every other part of session/join/join/ (types, state, pins, saver, jobs,
//! the rest of the admission, status).
//! History: docs/native/history/join.md
mod attention_filter;
mod c_api;
mod contexts_admit;
mod contexts_capture;
mod contexts_list;
mod cues_admit;
mod cues_capture;
mod cues_name;
mod cues_ordinal;
mod dues_find;
mod events_hold;
mod events_repost;
mod files_hash;
mod files_read;
mod files_write;
mod handover_mark;
mod identities_capture;
mod ids_map;
mod imports_observe;
mod jobs_write;
mod keys_cache;
mod levels_set;
mod modules_audit;
mod orders_text;
mod orders_walk;
mod packages_build;
mod packages_read;
mod packages_refuse;
mod patches_install;
mod portables_digest;
mod probe_keep;
mod raws_delete;
mod records;
mod saves_compress;
mod shapes_check;
mod shapes_hold;
mod shapes_reset;
mod state;
mod tables_heap;
mod types;

pub use orders_text::write_classes;
pub use orders_walk::{Classes, walk_orders};
pub use state::STATE;
