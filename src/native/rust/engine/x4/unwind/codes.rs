//! Windows unwind metadata for the stub's stack frame. These are two-byte slots, never instructions.

/// One action in the gate's prologue, in execution order.
#[repr(C)]
pub struct Operation {
    /// Offset just past this action.
    pub at: u8,
    /// Push, allocation or frame register.
    pub kind: u8,
    /// Register, byte count or packed frame byte.
    pub value: u16,
}

/// Save one nonvolatile register.
pub const PUSH: u8 = 0;
/// Allocate a multiple of eight bytes.
pub const ALLOCATE: u8 = 1;
/// Establish the frame register.
pub const FRAME: u8 = 2;
/// Stack pointer, never a valid frame register.
pub const STACK: u16 = 4;
/// Maximum number of slots per part.
pub const SLOTS: usize = 96;

/// The next complete operation, rejecting unknown kinds and truncated operands.
pub fn take<'a>(input: &mut &'a [u8]) -> Option<&'a [u8]> {
    let kind = input.get(1)?;
    let bytes = match kind & 15 {
        0 | 2 | 3 | 10 => 2,
        1 if kind >> 4 == 0 => 4,
        4 | 8 => 4,
        1 | 5 | 9 => 6,
        _ => return None,
    };
    let (item, rest) = input.split_at_checked(bytes)?;
    *input = rest;
    Some(item)
}

/// Append an entire operation or stop before changing the destination.
pub fn append(out: &mut [u8], n: &mut usize, item: &[u8]) -> Option<()> {
    let next = *n + item.len();
    out.get_mut(*n..next)?.copy_from_slice(item);
    *n = next;
    Some(())
}

/// Describe the stub's own stack changes from last to first.
pub fn own(ops: &[Operation], out: &mut [u8]) -> Option<(usize, u8, u8)> {
    let mut n = 0;
    let mut frame = 0;
    let mut previous = u8::MAX;
    let prolog = ops.last().map_or(0, |op| op.at);
    for op in ops.iter().rev() {
        let at = op.at;
        if at > previous {
            return None;
        }
        previous = at;
        let value = op.value;
        match op.kind {
            PUSH if value <= 15 => append(out, &mut n, &[at, (value << 4) as u8])?,
            ALLOCATE if value != 0 && value.is_multiple_of(8) => {
                let units = value / 8;
                if value <= 128 {
                    append(out, &mut n, &[at, 2 | ((units - 1) << 4) as u8])?;
                } else {
                    let [lo, hi] = units.to_le_bytes();
                    append(out, &mut n, &[at, 1, lo, hi])?;
                }
            }
            FRAME if frame == 0 && !matches!(value & 15, 0 | STACK) && value <= 255 => {
                append(out, &mut n, &[at, 3])?;
                frame = value as u8;
            }
            _ => return None,
        }
    }
    Some((n, prolog, frame))
}

/// Distance from the image's stack to the unwinder's base at the stub's call.
pub fn below(ops: &[Operation]) -> u32 {
    let mut depth = 0u32;
    for op in ops {
        let value = u32::from(op.value);
        match op.kind {
            PUSH => depth = depth.wrapping_add(8),
            ALLOCATE => depth = depth.wrapping_add(value),
            FRAME => return depth.wrapping_sub(16 * (value >> 4)),
            _ => {}
        }
    }
    depth
}

/// Move saved registers below the stub, widening both the integer and XMM saves to far offsets.
pub fn move_saves(mut input: &[u8], below: u32, out: &mut [u8]) -> Option<usize> {
    let mut n = 0;
    while !input.is_empty() {
        let item = take(&mut input)?;
        let op = item[1] & 15;
        let offset = match op {
            4 | 8 => u32::from(u16::from_le_bytes([item[2], item[3]])) * if op == 4 { 8 } else { 16 },
            5 | 9 => u32::from_le_bytes(item[2..6].try_into().ok()?),
            _ => {
                append(out, &mut n, item)?;
                continue;
            }
        };
        let kind = (item[1] & 0xf0) | if op < 8 { 5 } else { 9 };
        let [a, b, c, d] = offset.wrapping_add(below).to_le_bytes();
        append(out, &mut n, &[item[0], kind, a, b, c, d])?;
    }
    Some(n)
}
