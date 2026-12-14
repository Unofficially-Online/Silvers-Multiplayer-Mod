//! The gate supplies an actor index. The registry supplies the identity used in its draw key.
use x4::c::c_uint;
use x4::lockstep::seed;

x4::c_api! {
    module "core/seed" prefix x4seed;
    functions {
        fn actor_seed(domain: u64, tick: u64, actor: c_uint, stream: u64, ordinal: u64, detail: u64) -> u64 =
            seed(domain, tick, identity(actor), stream, ordinal, detail);
    }
    imports {
        fn identity(actor: c_uint) -> u64 = "actor_rng_identity(actor)";
    }
}
