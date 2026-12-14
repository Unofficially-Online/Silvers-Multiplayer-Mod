//! Standalone x86-64 archive for the Linux preload. No engine, game, allocator or Windows dependencies.
#![no_std]

extern crate self as x4;

// These core source modules have no platform imports. Reuse the gate's exact atan, atan2, conversions,
// floating-point environment and C pointer adapters without linking either Windows crate.
#[path = "x4/src/ffi.rs"]
pub mod ffi;
#[path = "x4/src/float.rs"]
pub mod float;
#[path = "engine/determinism/float/exact_reciprocal_sites/mod.rs"]
#[allow(dead_code, unused_imports)] // The preload needs only the shared instruction and window layout.
mod exact_reciprocal_sites;
use exact_reciprocal_sites::Window;

/// The scalar SSE2 root used by the portable kernels, independent of interposed libm symbols.
mod math {
    use core::arch::x86_64::{_mm_cvtsd_f64, _mm_set_sd, _mm_sqrt_sd};

    /// Evaluate SQRTSD once, as in pm_sqrt.
    pub fn sqrt(x: f64) -> f64 {
        // SAFETY: SSE2 is mandatory on the archive's only target, x86-64.
        unsafe {
            let arg = _mm_set_sd(x);
            _mm_cvtsd_f64(_mm_sqrt_sd(arg, arg))
        }
    }
}

/// Supply the ordinary C-export arm of the core macro for this standalone archive.
#[macro_export]
macro_rules! c_api_function {
    ([] $prefix:ident $name:ident ( $( $arg:ident : $ty:ty ),* ) $( -> $result:ty )? = $body:expr) => {
        #[doc = concat!("The shared library's ", stringify!($name), " entry.")]
        #[unsafe(export_name = concat!(stringify!($prefix), "_", stringify!($name)))]
        pub extern "C" fn $name( $( $arg : $ty ),* ) $( -> $result )? {
            $body
        }
    };
}

#[path = "engine/determinism/float/portable_math/shared/mod.rs"]
mod shared;

/// MSVC's FP marker when linking the standalone comparison with the Windows GNU C toolchain.
#[cfg(target_env = "msvc")]
#[unsafe(no_mangle)]
pub static _fltused: i32 = 0;

unsafe extern "C" {
    /// Abort the process without unwinding through the preload's caller.
    safe fn abort() -> !;
}

/// A failed invariant must never unwind across a C entry.
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    abort()
}
