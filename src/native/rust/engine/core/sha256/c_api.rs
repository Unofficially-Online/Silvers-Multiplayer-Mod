//! What the C unit sees of SHA-256 while C code still calls it (tools/dev/rust_shell.py): the NAT core's HMAC
//! part, the hybrid census, the join package's reader and writer and their tests; the context's layout.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::void as c_void;
use x4::c::*;

use super::digests_compute;
use super::types::{Context, DIGEST_BYTES};

/// The caller's context (C dereferences it: NULL ends the process, as C's fault).
fn context_of<'a>(c: *mut Context) -> &'a mut Context {
    slice_mut(c, 1).first_mut().expect("lockstep_sha256: c")
}

/// The `length` bytes at `data` (C reads them only when length > 0: NULL with length > 0 ends the process).
fn data_of<'a>(data: *const c_void, length: usize) -> &'a [u8] {
    if length == 0 {
        return &[];
    }
    assert!(!data.is_null(), "lockstep_sha256: data");
    slice(data.cast::<u8>(), length)
}

/// The caller's 32-byte digest buffer (C writes it: NULL ends the process).
fn out_of<'a>(out: *mut u8) -> &'a mut [u8; DIGEST_BYTES] {
    slice_mut(out, DIGEST_BYTES).try_into().expect("lockstep_sha256: out")
}

/// lockstep_sha256(data, n, out): one digest.
fn digest_into(data: *const c_void, length: usize, out: *mut u8) {
    let digest = digests_compute::digest(data_of(data, length));
    out_of(out).copy_from_slice(&digest);
}

x4::c_api! {
    module "core/sha256" prefix x4sha;
    functions {
        fn lockstep_sha256_init(c: *mut Context) = context_of(c).start();
        fn lockstep_sha256_update(c: *mut Context, data: *const c_void, length: usize) =
            context_of(c).update(data_of(data, length));
        fn lockstep_sha256_final(c: *mut Context, out: *mut u8) = context_of(c).finish(out_of(out));
        fn lockstep_sha256(data: *const c_void, length: usize, out: *mut u8) = digest_into(data, length, out);
    }
    layouts {
        type lockstep_sha256_ctx = Context {
            h: h, bytes: bytes, block: block, used: used, hardware: hardware
        };
    }
}
