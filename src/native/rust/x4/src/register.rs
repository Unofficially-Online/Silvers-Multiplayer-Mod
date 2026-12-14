//! The x64 general registers by their machine numbers: the numbers of the unwind codes (x4/unwind.h's UW_*), of
//! the instruction encodings and of the CONTEXT record's integer block (Rax at 0x78, each next one 8 bytes on).

/// One x64 general register; the value is its machine number (C's `UW_RAX` .. `UW_R15`).
#[repr(u8)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Register {
    /// rax (0)
    Rax = 0,
    /// rcx (1)
    Rcx = 1,
    /// rdx (2)
    Rdx = 2,
    /// rbx (3)
    Rbx = 3,
    /// rsp (4)
    Rsp = 4,
    /// rbp (5)
    Rbp = 5,
    /// rsi (6)
    Rsi = 6,
    /// rdi (7)
    Rdi = 7,
    /// r8 (8)
    R8 = 8,
    /// r9 (9)
    R9 = 9,
    /// r10 (10)
    R10 = 10,
    /// r11 (11)
    R11 = 11,
    /// r12 (12)
    R12 = 12,
    /// r13 (13)
    R13 = 13,
    /// r14 (14)
    R14 = 14,
    /// r15 (15)
    R15 = 15,
}

impl Register {
    /// The machine number (0 = rax .. 15 = r15).
    #[inline]
    pub const fn number(self) -> u8 {
        self as u8
    }
}
