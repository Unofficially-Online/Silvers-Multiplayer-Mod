//! The saving stub (C's psnd_stub, players/slots/pilot_present/stub.h): entered by a jump from inside an X4
//! function, it keeps rax..r11, the flags and xmm0..xmm5, runs X4's argument loads, calls our rule, puts its
//! answer where the site wants it, runs X4's replaced instructions and jumps back. Byte for byte the C's.
use super::code::{ABSOLUTE_JUMP, absolute_jump};
use crate::address::Address;
use crate::hook::Code;

/// push rax, rcx, rdx, r8, r9, r10, r11; pushfq.
const SAVE: [u8; 12] = [0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x9c];
/// movdqu [rsp+0x20..0x70], xmm0..xmm5.
const XMM_SAVE: [u8; 36] = [
    0xf3, 0x0f, 0x7f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x7f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x7f, 0x54, 0x24,
    0x40, 0xf3, 0x0f, 0x7f, 0x5c, 0x24, 0x50, 0xf3, 0x0f, 0x7f, 0x64, 0x24, 0x60, 0xf3, 0x0f, 0x7f, 0x6c,
    0x24, 0x70,
];
/// movdqu xmm0..xmm5, [rsp+0x20..0x70].
const XMM_BACK: [u8; 36] = [
    0xf3, 0x0f, 0x6f, 0x44, 0x24, 0x20, 0xf3, 0x0f, 0x6f, 0x4c, 0x24, 0x30, 0xf3, 0x0f, 0x6f, 0x54, 0x24,
    0x40, 0xf3, 0x0f, 0x6f, 0x5c, 0x24, 0x50, 0xf3, 0x0f, 0x6f, 0x64, 0x24, 0x60, 0xf3, 0x0f, 0x6f, 0x6c,
    0x24, 0x70,
];
/// popfq; pop r11, r10, r9, r8, rdx, rcx, rax.
const BACK: [u8; 12] = [0x9d, 0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59, 0x58];
/// `sub rsp, imm32` / `add rsp, imm32`.
const SUB_RSP: [u8; 3] = [0x48, 0x81, 0xec];
/// `add rsp, imm32`.
const ADD_RSP: [u8; 3] = [0x48, 0x81, 0xc4];
/// `mov rax, imm64`.
const MOV_RAX: [u8; 2] = [0x48, 0xb8];
/// `call rax`.
const CALL_RAX: [u8; 2] = [0xff, 0xd0];
/// `mov r12, rax`.
const TO_R12: [u8; 3] = [0x49, 0x89, 0xc4];
/// `mov [rsp+disp32], rax`.
const TO_STACK: [u8; 4] = [0x48, 0x89, 0x84, 0x24];
/// The most bytes of X4's argument loads or of X4's tail.
const MOST_COPIED: usize = 16;
/// The stub without the loads and the tail, at its longest (C's formula: 12+7+36+12+8+36+7+12+14).
const FIXED: usize =
    SAVE.len() + 7 + XMM_SAVE.len() + 12 + 8 + XMM_BACK.len() + 7 + BACK.len() + ABSOLUTE_JUMP;
/// The saved r9 and the saved rax above the frame.
const SAVED_R9: u32 = 0x18;
/// The saved rax above the frame.
const SAVED_RAX: u32 = 0x38;

/// Where the rule's answer goes (C's PSND_OUT_*).
#[repr(i32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Answer {
    /// Nowhere (PSND_OUT_NONE).
    None = 0,
    /// Into r12 (PSND_OUT_R12).
    R12 = 1,
    /// Into the saved r9, so r9 holds it after the stub (PSND_OUT_R9).
    SavedR9 = 2,
    /// Into the saved rax (PSND_OUT_RAX).
    SavedRax = 3,
}

impl Answer {
    /// C's `out` value; None for a value C refuses (its stub writes nothing).
    #[inline]
    pub const fn from_c(out: i32) -> Option<Self> {
        match out {
            0 => Some(Self::None),
            1 => Some(Self::R12),
            2 => Some(Self::SavedR9),
            3 => Some(Self::SavedRax),
            _ => None,
        }
    }
}

/// Where the site's jump is (C's `at_entry`): it decides the frame that keeps the call 16-aligned.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Entry {
    /// A function's first instruction (rsp 8 mod 16): frame 0x88.
    FunctionStart,
    /// Inside a function's body (rsp 16-aligned): frame 0x80.
    Body,
}

impl Entry {
    /// C's `at_entry` (nonzero: FunctionStart).
    #[inline]
    pub const fn from_c(at_entry: i32) -> Self {
        if at_entry != 0 { Self::FunctionStart } else { Self::Body }
    }

    /// The bytes the stub reserves below its pushes.
    #[inline]
    pub const fn frame(self) -> u32 {
        match self {
            Self::FunctionStart => 0x88,
            Self::Body => 0x80,
        }
    }
}

/// The saving stub into `out` (C's psnd_stub with `room` = out.len()): the bytes written; 0 and `out` untouched
/// when `load` or `tail` is longer than 16 bytes or the stub does not fit (C's own room formula, which counts the
/// answer's store at its longest).
pub fn saving_stub_into(
    out: &mut [u8],
    load: &[u8],
    call: Code,
    answer: Answer,
    entry: Entry,
    tail: &[u8],
    resume: Address,
) -> usize {
    if load.len() > MOST_COPIED || tail.len() > MOST_COPIED || FIXED + load.len() + tail.len() > out.len() {
        return 0;
    }
    let frame = entry.frame().to_le_bytes();
    let mut n = 0usize;
    let mut put = |bytes: &[u8]| {
        out[n..n + bytes.len()].copy_from_slice(bytes);
        n += bytes.len();
    };
    put(&SAVE);
    put(&SUB_RSP);
    put(&frame);
    put(&XMM_SAVE);
    put(load);
    put(&MOV_RAX);
    put(&(call.as_c() as u64).to_le_bytes());
    put(&CALL_RAX);
    match answer {
        Answer::None => {}
        Answer::R12 => put(&TO_R12),
        Answer::SavedR9 | Answer::SavedRax => {
            put(&TO_STACK);
            let above = if answer == Answer::SavedR9 { SAVED_R9 } else { SAVED_RAX };
            put(&(entry.frame() + above).to_le_bytes());
        }
    }
    put(&XMM_BACK);
    put(&ADD_RSP);
    put(&frame);
    put(&BACK);
    put(tail);
    put(&absolute_jump(resume.value()));
    n
}

/// A saving stub prepared in a buffer of `ROOM` bytes (C's `unsigned char stub[room]`), copied onto the page in a
/// write session (`CodeWriter::copy`). Only its first `bytes().len()` bytes are the stub.
pub struct StubBytes<const ROOM: usize> {
    buffer: [u8; ROOM],
    length: usize,
}

impl<const ROOM: usize> StubBytes<ROOM> {
    /// The saving stub (`saving_stub_into` with room ROOM); None when C's psnd_stub answers 0.
    pub fn saving(
        load: &[u8],
        call: Code,
        answer: Answer,
        entry: Entry,
        tail: &[u8],
        resume: Address,
    ) -> Option<Self> {
        let mut buffer = [0u8; ROOM];
        let length = saving_stub_into(&mut buffer, load, call, answer, entry, tail, resume);
        (length != 0).then_some(Self { buffer, length })
    }

    /// One more `jmp [rip+0]; dq to` after the stub (pres_play_stub's and mfs_leave_stub's second exit); false,
    /// nothing added, when it does not fit (C's `n + 14 > room`).
    pub fn then_jump(&mut self, to: Address) -> bool {
        if self.length + ABSOLUTE_JUMP > ROOM {
            return false;
        }
        self.buffer[self.length..self.length + ABSOLUTE_JUMP].copy_from_slice(&absolute_jump(to.value()));
        self.length += ABSOLUTE_JUMP;
        true
    }

    /// The stub's bytes.
    #[inline]
    pub fn bytes(&self) -> &[u8] {
        &self.buffer[..self.length]
    }
}
