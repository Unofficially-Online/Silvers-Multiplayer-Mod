//! Unwind entries for code of ours on a near page (x4/unwind.h's unwind_stub_add_in, which stays C until B5): so a
//! stack walk and an exception passing a stub find their way through it into X4's frame.
use core::ffi::{CStr, c_char};

use super::saving::Entry;
use crate::address::Address;
use crate::register::Register;

/// UNWIND_OP_PUSH: a register pushed.
const OP_PUSH: u8 = 0;
/// UNWIND_OP_ALLOC: rsp lowered by `value` bytes.
const OP_ALLOC: u8 = 1;
/// UNWIND_OP_FRAME: a frame register set from rsp.
const OP_FRAME: u8 = 2;

/// One instruction of a stub's own frame (C's unwind_op_t: `at` = the stub offset just past it), C's layout.
#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct UnwindOp {
    at: u8,
    op: u8,
    value: u16,
}

impl UnwindOp {
    /// C's UNWIND_PUSH(at, reg).
    #[inline]
    pub const fn push(at: u8, register: Register) -> Self {
        Self { at, op: OP_PUSH, value: register.number() as u16 }
    }

    /// C's UNWIND_ALLOC(at, bytes).
    #[inline]
    pub const fn alloc(at: u8, bytes: u16) -> Self {
        Self { at, op: OP_ALLOC, value: bytes }
    }

    /// C's UNWIND_FRAME(at, reg, offset): `lea reg, [rsp + 16 * offset]` after the pushes.
    #[inline]
    pub const fn frame(at: u8, register: Register, offset: u16) -> Self {
        Self { at, op: OP_FRAME, value: register.number() as u16 | (offset << 4) }
    }

    /// The saving stub's frame (C's psnd_unwind ops): rax..r11 pushed, the flags (8 bytes), then the frame.
    pub const fn saving_stub(entry: Entry) -> [Self; 9] {
        [
            Self::push(1, Register::Rax),
            Self::push(2, Register::Rcx),
            Self::push(3, Register::Rdx),
            Self::push(5, Register::R8),
            Self::push(7, Register::R9),
            Self::push(9, Register::R10),
            Self::push(11, Register::R11),
            Self::alloc(12, 8),
            Self::alloc(19, entry.frame() as u16),
        ]
    }
}

unsafe extern "C" {
    fn x4c_unwind_stub_add_in(
        base: *const u8,
        name: *const c_char,
        begin: *const u8,
        size: u32,
        site: u32,
        ops: *const UnwindOp,
        count: u32,
    ) -> i32;
}

/// Register the unwind entry of our code at `begin` (`size` bytes; C's unwind_stub_add_in on the image `base`):
/// `site_rva` = the 9.00 RVA of the X4 site it is jumped to from (it runs in that function's frame), 0 when it is
/// called; `ops` = its own frame in order (none for a frameless trampoline). False when C refuses (unwind_why).
/// Registering the same stub again is the same entry, as in C.
pub fn add_unwind(
    base: Address,
    name: &'static CStr,
    begin: Address,
    size: u32,
    site_rva: u32,
    ops: &[UnwindOp],
) -> bool {
    let ops_pointer = if ops.is_empty() { core::ptr::null() } else { ops.as_ptr() };
    // SAFETY: C's own function; `name` lives forever (the entry keeps it), `ops` is read during the call only.
    unsafe {
        x4c_unwind_stub_add_in(
            base.as_c().cast_const(),
            name.as_ptr(),
            begin.as_c().cast_const(),
            size,
            site_rva,
            ops_pointer,
            ops.len() as u32,
        ) != 0
    }
}
