//! Status rows: the C status builder (diagnostics/status_builder.h) call for call, so a ported status function is
//! the C one line by line (`status_u64(&row, "calls", n)` becomes `row.u64("calls", n)`), and its text is byte for
//! byte the C's: integers are written here (also at their widest in the test program's widest mode, as C's), and
//! every float and escape-hatch value goes through the C unit's own snprintf (x4c_format_*: UCRT's, or the test
//! program's widest-value snprintf). Writing follows snprintf: text cut at the buffer's end, ended by 0 after every
//! piece, the full length counted past the end.
use core::ffi::{CStr, c_char, c_int};
use core::fmt::Write;

use crate::bridge;
use crate::state::CText;

/// A row being built in a caller's buffer (C's `status_row`).
pub struct Row<'a> {
    out: &'a mut [u8],
    length: usize,
    separator: &'static str,
    items: i32,
    failed: bool,
    widest: bool,
}

/// Where a row stands, to take a part back to (C's `status_mark`).
#[derive(Clone, Copy, Debug)]
pub struct Mark {
    length: usize,
    items: i32,
    failed: bool,
}

/// A stack buffer for one formatted integer.
struct Digits {
    bytes: [u8; 48],
    used: usize,
}

impl Write for Digits {
    fn write_str(&mut self, s: &str) -> core::fmt::Result {
        let end = self.used + s.len();
        if end > self.bytes.len() {
            return Err(core::fmt::Error);
        }
        self.bytes[self.used..end].copy_from_slice(s.as_bytes());
        self.used = end;
        Ok(())
    }
}

impl<'a> Row<'a> {
    // ---- The row ----

    /// A new row at the start of `out` (status_begin): the first item has no separator; nothing is written yet.
    pub fn begin(out: &'a mut [u8]) -> Row<'a> {
        // SAFETY: a plain getter (0 outside the test program).
        let widest = unsafe { bridge::x4c_row_widest() } != 0;
        Row { out, length: 0, separator: " ", items: 0, failed: false, widest }
    }

    /// A row in a C buffer of `capacity` bytes (C's `char *out, size_t capacity`; c_api.rs).
    pub fn begin_c(out: *mut c_char, capacity: usize) -> Row<'a> {
        let out: &'a mut [u8] = if out.is_null() || capacity == 0 {
            &mut []
        } else {
            // SAFETY: the C caller passes a writable buffer of `capacity` bytes (the status-function contract).
            unsafe { core::slice::from_raw_parts_mut(out.cast::<u8>(), capacity) }
        };
        Row::begin(out)
    }

    /// A part that continues someone else's row (status_continue): its first item has the separator too.
    pub fn continue_at(out: &'a mut [u8]) -> Row<'a> {
        let mut row = Row::begin(out);
        row.items = 1;
        row
    }

    /// status_continue on a C buffer (c_api.rs).
    pub fn continue_c(out: *mut c_char, capacity: usize) -> Row<'a> {
        let mut row = Row::begin_c(out, capacity);
        row.items = 1;
        row
    }

    /// The separator before the next items (status_separator: a row of "a=1;b=2" takes ";").
    pub fn separator(&mut self, separator: &'static str) -> &mut Self {
        self.separator = separator;
        self
    }

    // ---- Writing (status_at, status_room, status_counted, status_append_text) ----

    fn room(&self) -> usize {
        self.out.len().saturating_sub(self.length)
    }

    fn counted(&mut self, written: c_int) {
        if written < 0 {
            self.failed = true;
            return;
        }
        self.length += written as usize;
    }

    /// Literal bytes as status_append_text writes a non-null text.
    fn piece(&mut self, bytes: &[u8]) {
        if self.failed {
            return;
        }
        let room = self.room();
        if room > 0 {
            let copied = bytes.len().min(room - 1);
            self.out[self.length..self.length + copied].copy_from_slice(&bytes[..copied]);
            self.out[self.length + copied] = 0;
        }
        self.length += bytes.len();
    }

    /// One integer conversion, written here (the digits are C's for %u %d %llu %lld %x %llx and widths).
    fn digits(&mut self, args: core::fmt::Arguments<'_>) {
        let mut digits = Digits { bytes: [0; 48], used: 0 };
        let _ = digits.write_fmt(args);
        let used = digits.used;
        self.piece(&digits.bytes[..used]);
    }

    /// One value through the C unit's snprintf (status_append_format).
    fn through_c(&mut self, call: impl FnOnce(*mut c_char, usize) -> c_int) {
        if self.failed {
            self.counted(0);
            return;
        }
        let room = self.room();
        let at = if room == 0 {
            core::ptr::null_mut()
        } else {
            self.out.as_mut_ptr().wrapping_add(self.length).cast::<c_char>()
        };
        let written = call(at, room);
        self.counted(written);
    }

    /// A part written by a function of the old (out, capacity) shape at the row's end: it gets the bytes left
    /// (empty past the end) and answers what snprintf would (status_counted(row, f(status_at, status_room))).
    pub fn write_part(&mut self, part: impl FnOnce(&mut [u8]) -> c_int) {
        if self.failed {
            self.counted(0);
            return;
        }
        let at = self.length.min(self.out.len());
        let written = part(&mut self.out[at..]);
        self.counted(written);
    }

    // ---- Values without a key (status_append_*) ----

    /// Literal text (status_append_text of a non-null text).
    pub fn append_text(&mut self, text: &str) -> &mut Self {
        self.piece(text.as_bytes());
        self
    }

    /// The bytes of our own buffer up to its first 0 (a char array printed with "%s").
    pub fn append_chars(&mut self, text: &[u8]) -> &mut Self {
        let end = text.iter().position(|&b| b == 0).unwrap_or(text.len());
        self.piece(&text[..end]);
        self
    }

    /// A C string kept in state (status_append_text): NULL goes through snprintf's "%s", as C's does.
    pub fn append_ctext(&mut self, text: CText) -> &mut Self {
        match text.bytes() {
            Some(bytes) => self.piece(bytes),
            None => {
                self.format_text(c"%s", CText::NULL);
            }
        }
        self
    }

    /// %u
    pub fn append_uint(&mut self, value: u32) -> &mut Self {
        let value = if self.widest { u32::MAX } else { value };
        self.digits(format_args!("{value}"));
        self
    }

    /// %d
    pub fn append_int(&mut self, value: i32) -> &mut Self {
        let value = if self.widest { i32::MIN } else { value };
        self.digits(format_args!("{value}"));
        self
    }

    /// %llu
    pub fn append_u64(&mut self, value: u64) -> &mut Self {
        let value = if self.widest { u64::MAX } else { value };
        self.digits(format_args!("{value}"));
        self
    }

    /// %lld
    pub fn append_i64(&mut self, value: i64) -> &mut Self {
        let value = if self.widest { i64::MIN } else { value };
        self.digits(format_args!("{value}"));
        self
    }

    /// %x
    pub fn append_hex(&mut self, value: u32) -> &mut Self {
        let value = if self.widest { u32::MAX } else { value };
        self.digits(format_args!("{value:x}"));
        self
    }

    /// %llx
    pub fn append_hex_u64(&mut self, value: u64) -> &mut Self {
        let value = if self.widest { u64::MAX } else { value };
        self.digits(format_args!("{value:x}"));
        self
    }

    /// %0*x (a negative width means left-justified with spaces, as C's).
    pub fn append_hex_digits(&mut self, value: u32, digits: i32) -> &mut Self {
        let value = if self.widest { u32::MAX } else { value };
        let width = digits.unsigned_abs() as usize;
        if digits < 0 {
            self.digits(format_args!("{value:<width$x}"));
        } else {
            self.digits(format_args!("{value:0width$x}"));
        }
        self
    }

    /// %0*llx
    pub fn append_hex_u64_digits(&mut self, value: u64, digits: i32) -> &mut Self {
        let value = if self.widest { u64::MAX } else { value };
        let width = digits.unsigned_abs() as usize;
        if digits < 0 {
            self.digits(format_args!("{value:<width$x}"));
        } else {
            self.digits(format_args!("{value:0width$x}"));
        }
        self
    }

    /// %016llx: addresses, digests, seeds.
    pub fn append_hex64(&mut self, value: u64) -> &mut Self {
        self.append_hex_u64_digits(value, 16);
        self
    }

    /// %c
    pub fn append_char(&mut self, value: u8) -> &mut Self {
        self.piece(&[value]);
        self
    }

    /// %.*f: a fixed number of decimals.
    pub fn append_fixed(&mut self, value: f64, decimals: i32) -> &mut Self {
        self.format_f64_precision(c"%.*f", decimals, value);
        self
    }

    /// %.*g: significant digits.
    pub fn append_general(&mut self, value: f64, digits: i32) -> &mut Self {
        self.format_f64_precision(c"%.*g", digits, value);
        self
    }

    // ---- The escape hatch: one value with a conversion no appender has (%#x, %+.0f, %.*s) ----

    /// One double: `row.format_f64(c"%+.0f", value)`.
    pub fn format_f64(&mut self, format: &CStr, value: f64) -> &mut Self {
        // SAFETY: the C wrapper calls snprintf with a buffer of `room` bytes (or NULL, 0) and one double.
        self.through_c(|at, room| unsafe { bridge::x4c_format_f64(at, room, format.as_ptr(), value) });
        self
    }

    /// A precision, then a double: `row.format_f64_precision(c"%.*e", 3, value)`.
    pub fn format_f64_precision(&mut self, format: &CStr, precision: i32, value: f64) -> &mut Self {
        // SAFETY: as format_f64, with an int then a double.
        self.through_c(|at, room| unsafe {
            bridge::x4c_format_f64_precision(at, room, format.as_ptr(), precision, value)
        });
        self
    }

    /// One unsigned int: `row.format_u32(c"%#x", value)`.
    pub fn format_u32(&mut self, format: &CStr, value: u32) -> &mut Self {
        // SAFETY: as format_f64, with one unsigned int.
        self.through_c(|at, room| unsafe { bridge::x4c_format_u32(at, room, format.as_ptr(), value) });
        self
    }

    /// One int: `row.format_i32(c"%+d", value)`.
    pub fn format_i32(&mut self, format: &CStr, value: i32) -> &mut Self {
        // SAFETY: as format_f64, with one int.
        self.through_c(|at, room| unsafe { bridge::x4c_format_i32(at, room, format.as_ptr(), value) });
        self
    }

    /// One unsigned long long: `row.format_u64(c"%#llx", value)`.
    pub fn format_u64(&mut self, format: &CStr, value: u64) -> &mut Self {
        // SAFETY: as format_f64, with one unsigned long long.
        self.through_c(|at, room| unsafe { bridge::x4c_format_u64(at, room, format.as_ptr(), value) });
        self
    }

    /// One long long: `row.format_i64(c"%+lld", value)`.
    pub fn format_i64(&mut self, format: &CStr, value: i64) -> &mut Self {
        // SAFETY: as format_f64, with one long long.
        self.through_c(|at, room| unsafe { bridge::x4c_format_i64(at, room, format.as_ptr(), value) });
        self
    }

    /// One C string (NULL allowed): `row.format_text(c"%-8s", text)`.
    pub fn format_text(&mut self, format: &CStr, text: CText) -> &mut Self {
        // SAFETY: as format_f64, with one C string pointer (a CText is NULL or a NUL-terminated string).
        self.through_c(|at, room| unsafe {
            bridge::x4c_format_text(at, room, format.as_ptr(), text.as_ptr())
        });
        self
    }

    /// "%.*s" of our own bytes: at most `text.len()` of them, fewer when a 0 comes first.
    pub fn format_bytes(&mut self, format: &CStr, text: &[u8]) -> &mut Self {
        let precision = text.len().min(i32::MAX as usize) as i32;
        // SAFETY: as format_f64; snprintf reads at most `precision` bytes of `text`, a live slice.
        self.through_c(|at, room| unsafe {
            bridge::x4c_format_text_precision(at, room, format.as_ptr(), precision, text.as_ptr().cast())
        });
        self
    }

    // ---- Items: the separator, then a key=value field or a bare word ----

    fn separate(&mut self) {
        if self.items > 0 {
            let separator = self.separator;
            self.piece(separator.as_bytes());
        }
        self.items += 1;
    }

    /// A word without a key (status_word).
    pub fn word(&mut self, word: &str) -> &mut Self {
        self.separate();
        self.append_text(word);
        self
    }

    /// A word kept as a C string (status_word of a variable).
    pub fn word_ctext(&mut self, word: CText) -> &mut Self {
        self.separate();
        self.append_ctext(word);
        self
    }

    /// "key=", for a compound value written by the appenders (status_key).
    pub fn key(&mut self, key: &str) -> &mut Self {
        self.separate();
        self.append_text(key);
        self.append_text("=");
        self
    }

    /// "<name><suffix>=" (status_key_join).
    pub fn key_join(&mut self, name: &str, suffix: &str) -> &mut Self {
        self.separate();
        self.append_text(name);
        self.append_text(suffix);
        self.append_text("=");
        self
    }

    /// "<name><suffix>=" with the name kept as a C string.
    pub fn key_join_ctext(&mut self, name: CText, suffix: &str) -> &mut Self {
        self.separate();
        self.append_ctext(name);
        self.append_text(suffix);
        self.append_text("=");
        self
    }

    /// "<prefix><index>=" (status_key_indexed).
    pub fn key_indexed(&mut self, prefix: &str, index: u32) -> &mut Self {
        self.separate();
        self.append_text(prefix);
        self.append_uint(index);
        self.append_text("=");
        self
    }

    /// status_uint
    pub fn uint(&mut self, key: &str, value: u32) -> &mut Self {
        self.key(key);
        self.append_uint(value);
        self
    }

    /// status_int
    pub fn int(&mut self, key: &str, value: i32) -> &mut Self {
        self.key(key);
        self.append_int(value);
        self
    }

    /// status_u64
    pub fn u64(&mut self, key: &str, value: u64) -> &mut Self {
        self.key(key);
        self.append_u64(value);
        self
    }

    /// status_i64
    pub fn i64(&mut self, key: &str, value: i64) -> &mut Self {
        self.key(key);
        self.append_i64(value);
        self
    }

    /// status_flag: a condition as 1 or 0 (a %u, also in the widest mode).
    pub fn flag(&mut self, key: &str, condition: bool) -> &mut Self {
        self.uint(key, u32::from(condition));
        self
    }

    /// status_hex
    pub fn hex(&mut self, key: &str, value: u32) -> &mut Self {
        self.key(key);
        self.append_hex(value);
        self
    }

    /// status_hex_u64
    pub fn hex_u64(&mut self, key: &str, value: u64) -> &mut Self {
        self.key(key);
        self.append_hex_u64(value);
        self
    }

    /// status_hex_digits
    pub fn hex_digits(&mut self, key: &str, value: u32, digits: i32) -> &mut Self {
        self.key(key);
        self.append_hex_digits(value, digits);
        self
    }

    /// status_hex_u64_digits
    pub fn hex_u64_digits(&mut self, key: &str, value: u64, digits: i32) -> &mut Self {
        self.key(key);
        self.append_hex_u64_digits(value, digits);
        self
    }

    /// status_hex64
    pub fn hex64(&mut self, key: &str, value: u64) -> &mut Self {
        self.key(key);
        self.append_hex64(value);
        self
    }

    /// status_char
    pub fn char(&mut self, key: &str, value: u8) -> &mut Self {
        self.key(key);
        self.append_char(value);
        self
    }

    /// status_text of a Rust string.
    pub fn text(&mut self, key: &str, text: &str) -> &mut Self {
        self.key(key);
        self.append_text(text);
        self
    }

    /// status_text of a C string kept in state (NULL prints as C's snprintf prints it).
    pub fn ctext(&mut self, key: &str, text: CText) -> &mut Self {
        self.key(key);
        self.append_ctext(text);
        self
    }

    /// status_text of our own char array (up to its first 0).
    pub fn chars(&mut self, key: &str, text: &[u8]) -> &mut Self {
        self.key(key);
        self.append_chars(text);
        self
    }

    /// status_fixed
    pub fn fixed(&mut self, key: &str, value: f64, decimals: i32) -> &mut Self {
        self.key(key);
        self.append_fixed(value, decimals);
        self
    }

    /// status_general
    pub fn general(&mut self, key: &str, value: f64, digits: i32) -> &mut Self {
        self.key(key);
        self.append_general(value, digits);
        self
    }

    // ---- Parts that go in whole or not at all ----

    /// status_mark_here
    pub fn mark(&self) -> Mark {
        Mark { length: self.length, items: self.items, failed: self.failed }
    }

    /// status_keep_whole: keeps the part since `mark` when more than `spare` bytes stay free, else takes it back
    /// (its bytes stay behind the row's end, as a cut snprintf left them) and answers false.
    pub fn keep_whole(&mut self, mark: Mark, spare: usize) -> bool {
        if !self.failed && self.length + spare < self.out.len() {
            return true;
        }
        self.length = mark.length;
        self.items = mark.items;
        self.failed = mark.failed;
        false
    }

    /// status_keep_whole_or_clear: as keep_whole, and a part taken back is cleared (the text ends at the mark).
    pub fn keep_whole_or_clear(&mut self, mark: Mark, spare: usize) -> bool {
        if self.keep_whole(mark, spare) {
            return true;
        }
        if self.length < self.out.len() {
            self.out[self.length] = 0;
        }
        false
    }

    /// status_has_room: more than `bytes` free after the row's end.
    pub fn has_room(&self, bytes: usize) -> bool {
        !self.failed && self.length + bytes < self.out.len()
    }

    // ---- The end: each status function keeps the answer its C gave ----

    /// status_fits: the whole row fits.
    pub fn fits(&self) -> bool {
        !self.failed && self.length < self.out.len()
    }

    /// status_end: the length; 0 when empty, cut or failed.
    pub fn end(&self) -> c_int {
        if !self.fits() || self.length == 0 { 0 } else { self.length as c_int }
    }

    /// status_end_or_negative: the length; -1 when cut or failed.
    pub fn end_or_negative(&self) -> c_int {
        if !self.fits() { -1 } else { self.length as c_int }
    }

    /// status_length: what one snprintf of the whole row would answer (-1 failed).
    pub fn length(&self) -> c_int {
        if self.failed { -1 } else { self.length as c_int }
    }

    /// The length so far (snprintf's count, may pass the capacity).
    pub fn len(&self) -> usize {
        self.length
    }

    /// Nothing counted yet.
    pub fn is_empty(&self) -> bool {
        self.length == 0
    }

    /// End the text with 0 at the end or at the cut (for a row whose buffer gets no piece at all) and answer the
    /// length.
    pub fn finish(&mut self) -> usize {
        if !self.out.is_empty() {
            let end = self.length.min(self.out.len() - 1);
            self.out[end] = 0;
        }
        self.length
    }
}
