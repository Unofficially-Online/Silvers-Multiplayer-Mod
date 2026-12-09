//! x4mp_gate.lib: the one static library build_native_gate.py links into x4lan_gate_64.dll (docs/NATIVE-RUST.md).
//! It holds the core and every Rust module; each module crate is named here so its exports are linked.
#![no_std]

extern crate engine;
extern crate view_points;
extern crate x4;

/// A panic ends the process at once, as a failed C assert does: no unwinding into X4's frames. __fastfail
/// (int 0x29) with FAST_FAIL_FATAL_APP_EXIT: the crash report names the gate's Rust as the place.
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    const FAST_FAIL_FATAL_APP_EXIT: u32 = 7;
    // SAFETY: int 0x29 never returns.
    unsafe { core::arch::asm!("int 0x29", in("ecx") FAST_FAIL_FATAL_APP_EXIT, options(noreturn)) }
}

/// LLVM's MSVC target references this marker whenever floating point is used; the MSVC CRT defines it, MinGW does not.
#[unsafe(no_mangle)]
#[used]
pub static _fltused: i32 = 0;
