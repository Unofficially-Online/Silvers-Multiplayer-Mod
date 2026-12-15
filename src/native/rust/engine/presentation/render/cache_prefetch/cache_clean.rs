//! Count the visits on X4's actual child loop. Zero combined flags avoid PropagateCacheFlags here, but
//! the recursive BuildCache may still do work below. The clean count is an upper bound, never a skip rule.
use core::sync::atomic::Ordering::Relaxed;
use core::sync::atomic::{AtomicU64, AtomicUsize};

use x4::Row;

use super::x4_needs::{FLAGS_LOAD, STOLEN};

/// Lua-only selector, disjoint from the hint distances (1..15).
pub const COUNT: u32 = 16;
/// Keep the diagnostic page separate so a change of K can never rewrite its code.
pub static PAGE: AtomicUsize = AtomicUsize::new(0);
/// Number of child edges visited since the gate loaded.
static VISITS: AtomicU64 = AtomicU64::new(0);
/// Edges where both the inherited and the pending flags are zero.
static CLEAN: AtomicU64 = AtomicU64::new(0);
/// Two increments, the original head, a conditional branch, a zero and the indirect jump.
pub const SIZE: usize = 57;

/// The only scratch register is RAX, dead on entry. On the nonzero path the original OR supplies both
/// EAX and flags. On the zero path XOR restores that exact result and all defined flags. No stack or call.
pub fn stub(resume: usize) -> [u8; SIZE] {
    let mut code = [
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, // mov rax, visits
        0xf0, 0x48, 0xff, 0x00, // lock inc qword [rax]
        0, 0, 0, 0, 0, // stolen instructions
        0, 0, 0, 0, 0, 0, // flags load
        0x75, 0x10, // jnz jump
        0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, // mov rax, clean
        0xf0, 0x48, 0xff, 0x00, // lock inc qword [rax]
        0x31, 0xc0, // xor eax, eax
        0xff, 0x25, 0, 0, 0, 0, // jmp [rip]
        0, 0, 0, 0, 0, 0, 0, 0,
    ];
    code[2..10].copy_from_slice(&(VISITS.as_ptr() as usize).to_le_bytes());
    code[14..19].copy_from_slice(&STOLEN);
    code[19..25].copy_from_slice(&FLAGS_LOAD);
    code[29..37].copy_from_slice(&(CLEAN.as_ptr() as usize).to_le_bytes());
    code[49..57].copy_from_slice(&resume.to_le_bytes());
    code
}

/// Monotone totals. The probe differences two status ticks so a sparse log still reports visits per step.
pub fn status(row: &mut Row<'_>) {
    let clean = CLEAN.load(Relaxed);
    row.append_text("mode=count visits=")
        .append_u64(VISITS.load(Relaxed))
        .append_text(" clean=")
        .append_u64(clean);
}
