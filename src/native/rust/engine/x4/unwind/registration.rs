//! Validate and assemble the private unwind information before C takes the registration lock.
use core::ffi::CStr;
use core::ptr;

use ::x4::c::refer_slice;
use ::x4::state::CText;

use super::c_api::{self, Entry};
use super::codes::{self, Operation, SLOTS};
use super::directory;
use super::frame::{self, Frame};

/// A registration borrows the original arguments until the add hook returns.
pub struct Request {
    /// Image of the site, also used for entries with no site.
    pub base: *const u8,
    /// Stable C diagnostic label.
    pub name: CText,
    /// First byte of the already written stub.
    pub begin: *const u8,
    /// Extent of the stub.
    pub size: u32,
    /// Site in the original build, or zero for a called stub.
    pub site: u32,
    /// Original operations pointer, including a possible null for no operations.
    pub ops: *const Operation,
    /// Number of operations.
    pub count: u32,
}

impl Request {
    /// Identify the image frame before considering whether to relocate any of its saves.
    fn image_frame(&self, out: &mut [u8]) -> Option<(i32, Frame)> {
        if self.site == 0 {
            return Some((1, Frame::default()));
        }
        let table = directory::presence(self.base);
        if table < 0 {
            c_api::frameless();
            return Some((table, Frame::default()));
        }
        let frame = frame::collect(self.base, c_api::map_site(self.site), out)?;
        Some((table, frame))
    }

    /// Build version-two information in execution-reverse order, including even-slot padding.
    fn prepare(&self) -> Result<*mut Entry, &'static CStr> {
        if self.begin.is_null() || self.size == 0 || self.size > 0x10000 {
            return Err(c"range");
        }
        if self.count != 0 && self.ops.is_null() {
            return Err(c"own_codes");
        }
        let ops = refer_slice(self.ops, self.count as usize);
        let mut info = [0; 4 + 2 * (2 * SLOTS + 1)];
        let (n, prolog, register) = codes::own(ops, &mut info[4..4 + 2 * SLOTS]).ok_or(c"own_codes")?;
        let mut image = [0; 2 * SLOTS];
        let (table, frame) = self.image_frame(&mut image).ok_or(c"frame_codes")?;
        if register != 0 && frame.register != 0 {
            return Err(c"two_frame_registers");
        }
        let dst = &mut info[4 + n..4 + n + 2 * SLOTS];
        let src = &image[..frame.length];
        let copied = if self.site != 0 && table > 0 && frame.register == 0 {
            codes::move_saves(src, codes::below(ops), dst).ok_or(c"frame_codes")?
        } else {
            dst[..src.len()].copy_from_slice(src);
            src.len()
        };
        let slots = u8::try_from((n + copied) / 2).map_err(|_| c"codes")?;
        info[..4].copy_from_slice(&[2, prolog, slots, register.max(frame.register)]);
        let size = 4 + (n + copied).next_multiple_of(4);
        Ok(c_api::publish(self, &info[..size], frame.root, table))
    }

    /// Only preflight failures set a reason here. The registry records its own errors.
    pub fn add(&self) -> *mut Entry {
        self.prepare().unwrap_or_else(|reason| {
            c_api::set_why(CText::of(reason));
            ptr::null_mut()
        })
    }
}

/// Index of an exact entry start in the permanent array, irrespective of added state.
pub fn index(address: usize) -> Option<usize> {
    let offset = address.checked_sub(c_api::entries())?;
    if offset >= c_api::entry_bytes() {
        return None;
    }
    let stride = c_api::entry_size();
    offset.is_multiple_of(stride).then_some(offset / stride)
}

/// A pointer into a matching entry is deliberately insufficient.
pub fn entry(address: usize) -> *mut Entry {
    index(address).map_or(ptr::null_mut(), |_| address as *mut Entry)
}
