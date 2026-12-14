//! Emit the same scalar SSE recipes for Windows and Linux into the caller's writable slot.
use super::Window;
use x4::ffi::{put, slice};

/// Copy the original instruction, relocating any RIP displacement.
const COPY: u32 = 0;
/// Reciprocal of the low lane.
const RCP: u32 = 1;
/// Reciprocal square root, rounded after both stages.
const RSQRT: u32 = 2;
/// First half of a recognized length calculation.
const SQRT: u32 = 3;
/// Final reciprocal folded into the preceding square root.
const CHAIN_END: u32 = 4;
/// A copy already preserved the root.
const COPY_END: u32 = 5;
/// Copy the root while preserving the remaining lanes.
const MOVE_END: u32 = 6;
/// One window slot, including its jump back.
const SLOT: usize = 128;

/// Decode a register-only scalar reciprocal instruction and its optional REX prefix.
fn registers(bytes: &[u8], kind: u32) -> Option<(u32, u32)> {
    if bytes.len() < 4 || bytes[0] != 0xf3 {
        return None;
    }
    let (rex, at) = if bytes[1] & 0xf0 == 0x40 { (bytes[1], 2) } else { (0, 1) };
    let op = if matches!(kind, RCP | CHAIN_END | COPY_END | MOVE_END) { 0x53 } else { 0x52 };
    if rex & 8 != 0 || bytes.len() != at + 3 || bytes[at] != 0x0f || bytes[at + 1] != op {
        return None;
    }
    let form = bytes[at + 2];
    if form >> 6 != 3 {
        return None;
    }
    Some((u32::from((form >> 3 & 7) | ((rex & 4) << 1)), u32::from((form & 7) | ((rex & 1) << 3))))
}

/// Progress is visible even on refusal, but the size output is written only on success.
struct Writer {
    /// Start of the caller's output buffer.
    start: *mut u8,
    /// Number of bytes emitted.
    used: usize,
}

impl Writer {
    /// Begin at the first byte without clearing the remaining slot.
    fn new(start: *mut u8) -> Self {
        Self { start, used: 0 }
    }

    /// Append a byte sequence in instruction order.
    fn append(&mut self, bytes: &[u8]) {
        for &byte in bytes {
            put(self.start.wrapping_add(self.used), byte);
            self.used += 1;
        }
    }

    /// Compute a displacement relative to the instruction end, refusing out-of-range targets.
    fn relative(&self, target: usize, following: usize) -> Option<[u8; 4]> {
        let end = self.start.wrapping_add(self.used + following) as usize;
        i32::try_from(target.wrapping_sub(end) as isize).ok().map(i32::to_le_bytes)
    }

    /// Encode a scalar stack operand, with an extra prefix for a high register.
    fn stack(&mut self, opcode: u8, reg: u32) {
        self.append(&[0xf3]);
        if reg >= 8 {
            self.append(&[0x44]);
        }
        self.append(&[0x0f, opcode, 4 | ((reg as u8 & 7) << 3), 0x24]);
    }

    /// Encode a RIP-relative mask or constant operand.
    fn constant(&mut self, opcode: u8, reg: u32, target: usize) -> Option<()> {
        if reg >= 8 {
            self.append(&[0x44]);
        }
        self.append(&[0x0f, opcode, 5 | ((reg as u8 & 7) << 3)]);
        self.append(&self.relative(target, 4)?);
        Some(())
    }

    /// Adjust the stack without changing flags, using disp8 whenever possible.
    fn adjust(&mut self, delta: i32) {
        self.append(&[0x48, 0x8d]);
        if let Ok(short) = i8::try_from(delta) {
            self.append(&[0x64, 0x24, short as u8]);
        } else {
            self.append(&[0xa4, 0x24]);
            self.append(&delta.to_le_bytes());
        }
    }

    /// Spill the source, optionally square-root it, install one in the low lane and divide.
    fn exact(&mut self, kind: u32, dest: u32, src: u32, constants: usize, drop: u32) -> Option<()> {
        self.adjust((drop as i32).wrapping_neg());
        self.stack(0x11, src);
        if kind == RSQRT {
            self.stack(0x51, dest);
            self.stack(0x11, dest);
        }
        self.constant(0x54, dest, constants)?;
        self.constant(0x56, dest, constants.wrapping_add(16))?;
        self.stack(0x5e, dest);
        self.adjust(drop as i32);
        Some(())
    }

    /// Copy an instruction and retarget its optional relative operand.
    fn copy(&mut self, bytes: &[u8], rip: usize, site: usize) -> Option<()> {
        let start = self.start.wrapping_add(self.used);
        self.append(bytes);
        if rip != 0 {
            let displacement = i32::from_le_bytes(bytes.get(rip..rip + 4)?.try_into().ok()?);
            let target = site.wrapping_add(bytes.len()).wrapping_add_signed(displacement as isize);
            let relocated = self.relative(target, 0)?;
            Self::new(start.wrapping_add(rip)).append(&relocated);
        }
        Some(())
    }

    /// Write one of the six replacements, checking the register relationship for each chain end.
    fn replace(&mut self, bytes: &[u8], kind: u32, constants: usize, drop: u32) -> Option<()> {
        let (dest, src) = registers(bytes, kind)?;
        match kind {
            SQRT => {
                self.append(bytes);
                put(self.start.wrapping_add(self.used - 2), 0x51);
            }
            CHAIN_END if dest == src => {}
            COPY_END | MOVE_END if dest != src => {
                if kind == MOVE_END {
                    self.append(&[0xf3]);
                    if dest >= 8 || src >= 8 {
                        self.append(&[0x40 | (u8::from(dest >= 8) << 2) | u8::from(src >= 8)]);
                    }
                    self.append(&[0x0f, 0x10, 0xc0 | ((dest as u8 & 7) << 3) | (src as u8 & 7)]);
                }
                self.exact(RCP, src, src, constants, drop)?;
            }
            RCP | RSQRT => self.exact(kind, dest, src, constants, drop)?,
            _ => return None,
        }
        Some(())
    }

    /// Walk one original instruction window, then branch back past the displaced bytes.
    fn window(
        &mut self,
        w: &Window,
        original: *const u8,
        site: usize,
        constants: usize,
        drop: u32,
    ) -> Option<()> {
        for i in 0..usize::from(w.count) {
            let insn = w.insn.get(i)?;
            let offset = usize::from(insn.offset);
            let length = usize::from(insn.length);
            if offset + length > usize::from(w.length) {
                return None;
            }
            let bytes = slice(original.wrapping_add(offset), length);
            let kind = u32::from(insn.kind);
            if kind == COPY {
                self.copy(bytes, usize::from(insn.rip), site.wrapping_add(offset))?;
            } else {
                self.replace(bytes, kind, constants, drop)?;
            }
            if self.used + 5 > SLOT {
                return None;
            }
        }
        let back = self.relative(site.wrapping_add(usize::from(w.length)), 5)?;
        self.append(&[0xe9]);
        self.append(&back);
        Some(())
    }
}

/// Commit the byte count only after the last instruction succeeded.
fn emit(out: *mut u8, size: *mut u32, write: impl FnOnce(&mut Writer) -> Option<()>) -> i32 {
    let mut writer = Writer::new(out);
    if write(&mut writer).is_none() {
        return 0;
    }
    put(size, writer.used as u32);
    1
}

x4::c_api_function!([] rs_xrcp fnv(p: *const u8, n: usize) -> u64 =
    super::hash_bytes(super::BASIS, slice(p, n)));

x4::c_api_function!([] rs_xrcp decode(insn: *const u8, length: u32, kind: u32,
    d: *mut u32, s: *mut u32) -> i32 = {
    if length < 4 { return 0; }
    let Some((dest, src)) = registers(slice(insn, length as usize), kind) else { return 0; };
    put(d, dest);
    put(s, src);
    1
});

x4::c_api_function!([] rs_xrcp rsp_op(p: *mut u8, op: u32, reg: u32) -> u32 = {
    let mut writer = Writer::new(p);
    writer.stack(op as u8, reg);
    writer.used as u32
});

x4::c_api_function!([] rs_xrcp rip_op(p: *mut u8, op: u32, reg: u32, target: *const u8, n: *mut u32) -> i32 =
    emit(p, n, |w| w.constant(op as u8, reg, target as usize)));

x4::c_api_function!([] rs_xrcp lea_rsp(p: *mut u8, delta: i32) -> u32 = {
    let mut writer = Writer::new(p);
    writer.adjust(delta);
    writer.used as u32
});

x4::c_api_function!([] rs_xrcp emit_exact(p: *mut u8, kind: u32, d: u32, s: u32, constants: *const u8,
    drop: u32, n: *mut u32) -> i32 =
    emit(p, n, |w| w.exact(kind, d, s, constants as usize, drop)));

x4::c_api_function!([] rs_xrcp emit_window(out: *mut u8, window: *const Window, original: *const u8,
site: *const u8, constants: *const u8, drop: u32, size: *mut u32) -> i32 =
emit(out, size, |w| {
    let row = slice(window, 1).first()?;
    w.window(row, original, site as usize, constants as usize, drop)
}));
