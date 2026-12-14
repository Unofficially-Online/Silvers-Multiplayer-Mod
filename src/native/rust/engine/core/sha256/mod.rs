//! SHA-256: a portable SHA-256 (FIPS 180-4) for code that cannot use BCrypt: the NAT module's HMAC, the
//! hybrid census and the join package's digests. Always on: a helper (the Linux gate's CPU-instruction path
//! stays C). Limits: the same results as BCrypt SHA-256; original code. History:
//! docs/native/history/sha256.md
mod blocks_compress;
mod c_api;
mod digests_compute;
mod types;

pub use digests_compute::digest;
pub use types::Context;
