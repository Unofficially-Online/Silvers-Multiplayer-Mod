//! Status rows: the Rust twin of the C status builder. Text byte-identical to C's snprintf for the conversions
//! the gate uses, with snprintf's contract (the full length is counted, at most capacity-1 bytes and a NUL are
//! written), and the test program's "widest" mode (test_wide_snprintf.h: every integer printed at the widest
//! value of its C type), so the widest-row test measures Rust rows as it measures C rows.
use core::ffi::{CStr, c_char, c_int};
use core::fmt::Write;

use crate::bridge;

/// A row being written into a caller's buffer.
pub struct Row<'a> {
    out: &'a mut [u8],
    at: usize,
    widest: bool,
}

impl<'a> Row<'a> {
    /// A row into a C buffer of `capacity` bytes (C's `char *out,size_t capacity`).
    pub fn begin_c(out: *mut c_char, capacity: usize) -> Row<'a> {
        let out: &'a mut [u8] = if out.is_null() || capacity == 0 {
            &mut []
        } else {
            // SAFETY: the C caller passes a writable buffer of `capacity` bytes (the status-function contract).
            unsafe { core::slice::from_raw_parts_mut(out.cast::<u8>(), capacity) }
        };
        Row::begin(out)
    }

    /// A row into our own buffer.
    pub fn begin(out: &'a mut [u8]) -> Row<'a> {
        // SAFETY: a plain getter (0 outside the test program).
        let widest = unsafe { bridge::x4c_row_widest() } != 0;
        Row { out, at: 0, widest }
    }

    fn put(&mut self, bytes: &[u8]) {
        for &b in bytes {
            if self.at + 1 < self.out.len() {
                self.out[self.at] = b;
            }
            self.at += 1;
        }
    }

    /// Literal text (%s of a Rust string, or the format's own words).
    pub fn text(&mut self, s: &str) -> &mut Self {
        self.put(s.as_bytes());
        self
    }

    /// %s of a C string (null prints "(null)" as the C runtime does).
    pub fn cstr(&mut self, s: *const c_char) -> &mut Self {
        if s.is_null() {
            self.put(b"(null)");
        } else {
            // SAFETY: a NUL-terminated string from our own state (a C literal or a CStr constant).
            let bytes = unsafe { CStr::from_ptr(s) }.to_bytes();
            self.put(bytes);
        }
        self
    }

    /// Bytes up to the first NUL of our own buffer (%s of a char array).
    pub fn chars(&mut self, s: &[u8]) -> &mut Self {
        let end = s.iter().position(|&b| b == 0).unwrap_or(s.len());
        self.put(&s[..end]);
        self
    }

    fn fmt(&mut self, args: core::fmt::Arguments<'_>) {
        struct Sink<'r, 'a>(&'r mut Row<'a>);
        impl Write for Sink<'_, '_> {
            fn write_str(&mut self, s: &str) -> core::fmt::Result {
                self.0.put(s.as_bytes());
                Ok(())
            }
        }
        let _ = Sink(self).write_fmt(args);
    }

    /// %llu
    pub fn u64(&mut self, v: u64) -> &mut Self {
        let v = if self.widest { u64::MAX } else { v };
        self.fmt(format_args!("{v}"));
        self
    }
    /// %lld
    pub fn i64(&mut self, v: i64) -> &mut Self {
        let v = if self.widest { i64::MIN } else { v };
        self.fmt(format_args!("{v}"));
        self
    }
    /// %u
    pub fn u32(&mut self, v: u32) -> &mut Self {
        let v = if self.widest { u32::MAX } else { v };
        self.fmt(format_args!("{v}"));
        self
    }
    /// %d (int) and %ld (LONG: 32 bits on Windows)
    pub fn i32(&mut self, v: i32) -> &mut Self {
        let v = if self.widest { i32::MIN } else { v };
        self.fmt(format_args!("{v}"));
        self
    }
    /// %x
    pub fn hex32(&mut self, v: u32) -> &mut Self {
        let v = if self.widest { u32::MAX } else { v };
        self.fmt(format_args!("{v:x}"));
        self
    }
    /// %08x
    pub fn hex32_8(&mut self, v: u32) -> &mut Self {
        let v = if self.widest { u32::MAX } else { v };
        self.fmt(format_args!("{v:08x}"));
        self
    }
    /// %llx
    pub fn hex64(&mut self, v: u64) -> &mut Self {
        let v = if self.widest { u64::MAX } else { v };
        self.fmt(format_args!("{v:x}"));
        self
    }
    /// %016llx
    pub fn hex64_16(&mut self, v: u64) -> &mut Self {
        let v = if self.widest { u64::MAX } else { v };
        self.fmt(format_args!("{v:016x}"));
        self
    }

    /// The full length so far (snprintf's return value).
    pub fn len(&self) -> usize {
        self.at
    }

    /// Nothing written yet.
    pub fn is_empty(&self) -> bool {
        self.at == 0
    }

    /// NUL-terminate (as snprintf, at the end or at capacity-1) and return snprintf's value.
    pub fn finish(&mut self) -> usize {
        if !self.out.is_empty() {
            let end = self.at.min(self.out.len() - 1);
            self.out[end] = 0;
        }
        self.at
    }

    /// The gate's status-function contract: the length when the row fits (0 < n < capacity), else 0.
    pub fn end(mut self) -> c_int {
        let n = self.finish();
        if n > 0 && n < self.out.len() { n as c_int } else { 0 }
    }
}
