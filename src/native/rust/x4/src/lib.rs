//! The audited core of the gate's Rust (docs/NATIVE-RUST.md).
//!
//! Every `unsafe` line of the gate's Rust lives in this crate. Modules are safe Rust on top of it: they reach X4's
//! memory, X4's functions, code patches, Windows and the C gate only through the functions here.
//! Rules this crate keeps for everyone:
//! - X4 memory is read through the gate's one guarded read (`mem`), never by a plain dereference, except where
//!   X4 itself just handed us the object (documented per function).
//! - X4 functions are called at the addresses the facts name, with the Windows x64 C ABI (`call`).
//! - Code is changed only by compare-and-swap of aligned 16-byte blocks (`patch`).
//! - Module state is `Global<T>` (C's plain statics, same layout) or an atomic where C used Interlocked*.
//! - Floating point follows C's rules: no fast-math, no FMA contraction, SSE2 only (`float`).
#![no_std]
// X4 addresses are values here: a function taking one is safe because it reads through the gate's guard or keeps a
// contract documented at it (a C prototype's, a fact's pin). That set of functions is the audited boundary.
#![allow(clippy::not_unsafe_ptr_arg_deref)]

pub mod bridge;
pub mod call;
pub mod facts;
pub mod ffi;
pub mod float;
#[rustfmt::skip] // x4gen's generator output, byte for byte (x4_facts.py --check)
pub mod generated;
pub mod global;
pub mod guard;
pub mod handle;
pub mod image;
pub mod mem;
pub mod module;
pub mod os;
pub mod patch;
pub mod row;
pub mod stack;
pub mod sync;
pub mod thunk;

pub use generated as data;
pub use generated::Component;
pub use global::Global;
pub use row::Row;

/// A C `int`.
pub type CInt = core::ffi::c_int;
/// An untyped pointer as C passes it (X4 objects arrive so from X4 and from the C gate).
pub type Ptr = *mut core::ffi::c_void;
