//! Collect the prologue already executed at an image site and flatten its chained parents.
use core::mem::size_of;

use super::directory::{self, Function};
use super::{c_api, codes};

/// A chained runtime function follows the even-padded codes.
const CHAIN: u8 = 4 << 3;
/// Limit used by both walks. Frame copying includes level zero through this level.
const LIMIT: usize = 32;

/// Read exactly four bytes for each level before deciding how much of its body to copy.
fn header(base: usize, data: u32) -> Option<[u8; 4]> {
    let mut head = [0; 4];
    c_api::read(base.wrapping_add(data as usize), &mut head)?;
    Some(head)
}

/// Frame metadata from the active image. Length counts bytes in the output, without padding.
#[derive(Default)]
pub struct Frame {
    /// Bytes occupied by complete slots.
    pub length: usize,
    /// Register and its scaled offset.
    pub register: u8,
    /// Begin RVA of the first fragment.
    pub root: u32,
}

impl Frame {
    /// Copy only reached operations, resetting their code offsets even before a frame byte mismatch.
    fn copy(&mut self, mut input: &[u8], reached: u32, register: u8, out: &mut [u8]) -> Option<()> {
        while !input.is_empty() {
            let item = codes::take(&mut input)?;
            if u32::from(item[0]) <= reached {
                let start = self.length;
                codes::append(out, &mut self.length, item)?;
                out[start] = 0;
                if item[1] & 15 == 3 {
                    if self.register != 0 && self.register != register {
                        return None;
                    }
                    self.register = register;
                }
            }
        }
        Some(())
    }
}

/// Reread the selected fragment, then follow version-one chains with a single body read per level.
pub fn collect(base: *const u8, rva: u32, out: &mut [u8]) -> Option<Frame> {
    let at = directory::function(base, rva)?;
    let mut fragment = Function::read(at as usize)?;
    let offset = rva.wrapping_sub(fragment.begin);
    let mut frame = Frame::default();
    for level in 0..=LIMIT {
        let [flags, prolog, count, register] = header(base as usize, fragment.data)?;
        if flags & 7 != 1 {
            return None;
        }
        let codes = 2 * usize::from(count);
        let parent = codes.next_multiple_of(4);
        let chained = flags & CHAIN != 0;
        let size = if chained { parent + size_of::<Function>() } else { codes };
        let mut body = [0; 2 * 256 + 16];
        let start = base.wrapping_add(fragment.data as usize).wrapping_add(4);
        c_api::read(start as usize, &mut body[..size])?;
        let reached = if level == 0 && offset < u32::from(prolog) { offset } else { u32::MAX };
        frame.copy(&body[..codes], reached, register, out)?;
        if !chained {
            frame.root = fragment.begin;
            return Some(frame);
        }
        fragment = Function::decode(&body[parent..size])?;
    }
    None
}

/// Only determine the nonvolatile frame register. Here both versions are supported, at most 32 levels.
pub fn register(base: u64, mut fragment: Function) -> Option<i32> {
    let mut found = 0;
    for _ in 0..LIMIT {
        if fragment.data & 1 != 0 {
            return None;
        }
        let [flags, _, count, packed] = header(base as usize, fragment.data)?;
        if !matches!(flags & 7, 1 | 2) {
            return None;
        }
        let reg = packed & 15;
        if reg != 0 {
            if found != 0 && found != reg {
                return None;
            }
            found = reg;
        }
        if flags & CHAIN == 0 {
            return Some(i32::from(found));
        }
        let parent = 4 + (2 * usize::from(count)).next_multiple_of(4);
        let at = (base as usize).wrapping_add(fragment.data as usize).wrapping_add(parent);
        fragment = Function::read(at)?;
    }
    None
}
