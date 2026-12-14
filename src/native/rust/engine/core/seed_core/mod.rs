//! Schema 2 draws for every keyed stream. The gate and the Rust callers share the integer mix in
//! x4::lockstep, including the salt and the order in which each field enters the key.
mod c_api;
