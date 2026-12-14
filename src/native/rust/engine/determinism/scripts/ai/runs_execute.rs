//! The fixture's random stream is scoped to one interpreter run, including an unwind through that run.
use x4::c::Opaque;
use x4::guard::{self, Flow};
use x4::{Address, gate, os, tls};

use super::c_api;
use super::types::Run;

/// Domain of the per-actor AI script stream.
const AI_SCRIPT: u64 = u64::from_be_bytes(*b"AI_SCRIP");

/// Fetch the current thread's RNG immediately before the call. Event delivery also asks for this word.
#[inline(never)]
pub fn current_rng() -> Address {
    tls::random_word_address()
}

/// No thread RNG means a zero sample. The interpreter still runs.
fn read(rng: Address) -> u64 {
    if rng.is_null() { 0 } else { rng.load_plain() }
}

/// Seed, sample and call, restoring the caller's RNG and last error even when the interpreter unwinds.
pub fn execute(original: Option<Run>, at: Address, actor: u32, rng: Address, exec: Opaque) {
    let saved = read(rng);
    let restore = c_api::seeded() != 0 && !rng.is_null();
    guard::finally_flow(
        || {
            if restore {
                let sample = c_api::sample(at);
                rng.store_plain(c_api::actor_seed(
                    AI_SCRIPT,
                    gate::tick(),
                    actor,
                    sample.script_hash.get(),
                    sample.calls.get(),
                    sample.pc_before.get(),
                ));
            }
            c_api::sample(at).rng_before.set(read(rng));
            original.expect("ai_execute original")(exec);
            c_api::sample(at).rng_after.set(read(rng));
            Flow::Done(())
        },
        |abnormal| {
            let error = os::last_error();
            if restore {
                rng.store_plain(saved);
            }
            if abnormal {
                c_api::failure_interlocked();
            }
            os::set_last_error(error);
        },
    );
}
