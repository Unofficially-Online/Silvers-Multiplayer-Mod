//! Join sref: a joiner's script positions and rotations keep the session's exact bits. The saver notes each value
//! its join save's <ref> writers are given; the joiner's load puts a note's bits where a <ref> reader built a value
//! from the rounded text, when the note fits within its kind's bound (up to 16 notes ahead).
//! The redirect of X4's four calls and the hook stay C (join_sref/c_kept.h). Turn on: native_gate_join_sref, a join
//! default. History: docs/native/history/join_sref.md
mod c_api;
mod calls_arm;
mod notes_apply;
mod notes_find;
mod notes_write;
mod package_write;
mod state;
mod types;
