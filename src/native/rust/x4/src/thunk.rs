//! Entry thunks for patched sites in the middle of X4's code, where the registers are X4's and not a call's.
//!
//! `register_thunk!(name, hook)` makes a naked function that saves every volatile register (rax, rcx, rdx, r8-r11,
//! xmm0-xmm5) into a `Registers` record on the stack, calls `hook(&mut Registers)` with the ABI's alignment and
//! shadow space, loads the (possibly changed) record back and returns. A patched `call rel32` at the site reaches
//! it through a jump stub on a near page (`patch::make_jump_stub`). Where a site is a real call of a known
//! signature (most of the gate's hooks, view_points' two), no thunk is needed: an `extern "C" fn` is the target.
//! Thunks that must jump back into X4 mid-function (no `ret`) or steal bytes stay hand-written per site, in this
//! crate, beside their test.

/// The volatile registers at the site, as the thunk saved them.
#[repr(C)]
#[derive(Debug, Default, Clone, Copy)]
pub struct Registers {
    pub rax: u64,
    pub rcx: u64,
    pub rdx: u64,
    pub r8: u64,
    pub r9: u64,
    pub r10: u64,
    pub r11: u64,
    pub pad: u64,
    pub xmm: [[u64; 2]; 6],
}

/// A naked thunk `$name` that calls `$hook: extern "C" fn(&mut Registers)` with the site's volatile registers.
#[macro_export]
macro_rules! register_thunk {
    ($name:ident, $hook:path) => {
        /// # Safety
        /// Only X4's patched site calls it, with the registers as that site has them.
        #[unsafe(naked)]
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $name() {
            core::arch::naked_asm!(
                // 0xa0 = 8 GPR slots (0x40) + 6 xmm (0x60); +0x28 shadow/alignment: at entry rsp = 8 mod 16.
                "sub rsp, 0xc8",
                "mov [rsp+0x28], rax",
                "mov [rsp+0x30], rcx",
                "mov [rsp+0x38], rdx",
                "mov [rsp+0x40], r8",
                "mov [rsp+0x48], r9",
                "mov [rsp+0x50], r10",
                "mov [rsp+0x58], r11",
                "movdqu [rsp+0x68], xmm0",
                "movdqu [rsp+0x78], xmm1",
                "movdqu [rsp+0x88], xmm2",
                "movdqu [rsp+0x98], xmm3",
                "movdqu [rsp+0xa8], xmm4",
                "movdqu [rsp+0xb8], xmm5",
                "lea rcx, [rsp+0x28]",
                "call {hook}",
                "mov rax, [rsp+0x28]",
                "mov rcx, [rsp+0x30]",
                "mov rdx, [rsp+0x38]",
                "mov r8, [rsp+0x40]",
                "mov r9, [rsp+0x48]",
                "mov r10, [rsp+0x50]",
                "mov r11, [rsp+0x58]",
                "movdqu xmm0, [rsp+0x68]",
                "movdqu xmm1, [rsp+0x78]",
                "movdqu xmm2, [rsp+0x88]",
                "movdqu xmm3, [rsp+0x98]",
                "movdqu xmm4, [rsp+0xa8]",
                "movdqu xmm5, [rsp+0xb8]",
                "add rsp, 0xc8",
                "ret",
                hook = sym $hook,
            )
        }
    };
}

/// The demonstration hook the gate test calls through `x4_thunk_demo`: rax = 2*rcx + rdx, xmm0 low = xmm1 low.
pub extern "C" fn demo_hook(registers: &mut Registers) {
    registers.rax = registers.rcx.wrapping_mul(2).wrapping_add(registers.rdx);
    registers.xmm[0][0] = registers.xmm[1][0];
}

register_thunk!(x4_thunk_demo_entry, demo_hook);
