//! The keyed-draw mix of the gate (C's core/seed_core.h, RNG schema 2), inline in Rust: the same integer steps,
//! so every result is the C's bit for bit (test_x4_rust.c compares both on millions of inputs).

/// C's `LOCKSTEP_RNG_SCHEMA`: the schema number the status rows report.
pub const RNG_SCHEMA: u32 = 2;

/// The salt of every seed: the ASCII text "X4LSEED2".
const SEED_SALT: u64 = 0x5834_4c53_4545_4432;

/// C's `lockstep_mix(x)`: the SplitMix64 finalizer.
#[inline(always)]
pub const fn mix(x: u64) -> u64 {
    let x = (x ^ (x >> 30)).wrapping_mul(0xbf58_476d_1ce4_e5b9);
    let x = (x ^ (x >> 27)).wrapping_mul(0x94d0_49bb_1331_11eb);
    x ^ (x >> 31)
}

/// C's `lockstep_seed(domain, tick, actor, stream, ordinal, detail)`: one draw's seed, each key field mixed alone.
#[inline(always)]
pub const fn seed(domain: u64, tick: u64, actor: u64, stream: u64, ordinal: u64, detail: u64) -> u64 {
    let x = mix(SEED_SALT ^ domain);
    let x = mix(x ^ tick);
    let x = mix(x ^ actor);
    let x = mix(x ^ stream);
    let x = mix(x ^ ordinal);
    mix(x ^ detail)
}
