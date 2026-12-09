//! Entries the core's test program (src/native/engine/x4/tests/test_x4_rust.c) calls to compare this crate with
//! the C unit: status rows against the C builder byte for byte, the C runtime's sort and search, the Lua calls,
//! the math symbols. Small; linked into the DLL as dead code.
use core::cmp::Ordering;
use core::ffi::{c_char, c_int, c_void};

use crate::lua::Lua;
use crate::row::Row;
use crate::state::CText;

/// Row `kind` of the test's table built in `out`; the answer of status_length (the C test builds the same row with
/// the C builder and compares every byte of the buffer and the answer).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_row(
    kind: c_int,
    out: *mut c_char,
    capacity: usize,
    a: u64,
    b: f64,
    c: c_int,
) -> c_int {
    let mut row = Row::begin_c(out, capacity);
    match kind {
        0 => {
            row.uint("k", a as u32);
        }
        1 => {
            row.int("k", a as i32);
        }
        2 => {
            row.u64("k", a);
        }
        3 => {
            row.i64("k", a as i64);
        }
        4 => {
            row.hex("k", a as u32);
        }
        5 => {
            row.hex_u64("k", a);
        }
        6 => {
            row.hex_digits("k", a as u32, c);
        }
        7 => {
            row.hex_u64_digits("k", a, c);
        }
        8 => {
            row.hex64("k", a);
        }
        9 => {
            row.char("k", a as u8);
        }
        10 => {
            row.text("k", "word");
        }
        11 => {
            row.fixed("k", b, c);
        }
        12 => {
            row.general("k", b, c);
        }
        13 => {
            row.flag("k", a != 0);
        }
        14 => {
            row.ctext("k", CText::NULL);
        }
        15 => {
            row.key_indexed("slot", a as u32);
            row.append_u64(a);
        }
        16 => {
            row.key("turn");
            row.format_f64(c"%+.0f", b);
        }
        17 => {
            row.word("row");
            row.u64("a", a);
            row.separator(";");
            row.fixed("b", b, 3);
            let mark = row.mark();
            row.text("part", "abcdefghij");
            row.keep_whole(mark, 4);
            row.int("c", c);
            let mark = row.mark();
            row.text("tail", "0123456789");
            row.keep_whole_or_clear(mark, 2);
        }
        18 => {
            row.key_join("name", "_keyed");
            row.append_uint(a as u32);
            row.word_ctext(CText::of(c"end"));
        }
        _ => {}
    }
    row.length()
}

/// The ends of a row (C's status_end, status_end_or_negative, status_fits) after `x4_test_row`'s row 17.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_row_ends(out: *mut c_char, capacity: usize, a: u64, ends: *mut c_int) {
    let mut row = Row::begin_c(out, capacity);
    row.word("row");
    row.u64("a", a);
    let results = [row.end(), row.end_or_negative(), c_int::from(row.fits())];
    crate::ffi::slice_mut(ends, 3).copy_from_slice(&results);
}

/// Sort `count` pairs (key, tag) by key with UCRT's sort, as C's qsort with `(int)a->key - (int)b->key`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_sort(items: *mut [u32; 2], count: usize) {
    let items = crate::ffi::slice_mut(items, count);
    crate::crt::sort(items, |a, b| (a[0] as i32).wrapping_sub(b[0] as i32));
}

/// The index bsearch finds for `key` among `count` sorted pairs; -1 none.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_search(items: *const [u32; 2], count: usize, key: u32) -> c_int {
    let items = crate::ffi::slice(items, count);
    match crate::crt::search(&key, items, |k, item| (*k as i32).wrapping_sub(item[0] as i32)) {
        Some(index) => index as c_int,
        None => -1,
    }
}

/// A Lua method through x4::lua: number(1), text(2), then pushes: the number doubled, a flag, nil, the text, and
/// a status row named "lua_test_status" built in a `capacity`-byte buffer (cut when small). Answers 5.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_lua(state: *mut c_void, capacity: usize) -> c_int {
    let mut lua = Lua::from_c(state);
    let number = lua.number(1);
    let mut text = [0u8; 32];
    let length = match lua.text(2) {
        Some(bytes) => {
            let n = bytes.len().min(text.len());
            text[..n].copy_from_slice(&bytes[..n]);
            n
        }
        None => 0,
    };
    lua.push_number(number * 2.0);
    lua.push_flag(number > 1.0);
    lua.push_nil();
    lua.push_text(&text[..length]);
    let mut out = [0u8; 256];
    let capacity = capacity.min(out.len());
    lua.push_status_row(c"lua_test_status", &mut out[..capacity], |row| {
        row.u64("number", crate::float::to_u64_c(number));
        row.chars("text", &text[..length]);
        row.end()
    });
    5
}

/// One math function of x4::math by number, for the bit comparison with the C unit's call.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_math(kind: c_int, x: f64, y: f64) -> f64 {
    use crate::math;
    match kind {
        0 => math::sin(x),
        1 => math::cos(x),
        2 => math::exp(x),
        3 => math::log(x),
        4 => math::pow(x, y),
        5 => math::atan2(x, y),
        6 => math::fmod(x, y),
        7 => math::floor(x),
        8 => math::sqrt(x),
        9 => math::acos(x),
        10 => math::fabs(x),
        11 => f64::from(math::sinf(x as f32)),
        12 => f64::from(math::sqrtf(x as f32)),
        _ => match x.partial_cmp(&y) {
            Some(Ordering::Less) => -1.0,
            _ => 0.0,
        },
    }
}

/// x4's occupied container of a stand-in entity (test_x4_rust.c compares it with x4/player.h's on the same objects).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_occupied(entity: usize) -> usize {
    let found = crate::Address::new(entity).component().and_then(|object| object.occupied_container());
    found.map_or(0, |container| container.ptr() as usize)
}

/// Address's plain and interlocked word access on the test's word (5 at the start): the answers in bytes, from the
/// top: the plain load after a plain store of 7, two compare-exchanges' previous values, the SeqCst load.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_words(word: *mut u64) -> u64 {
    let at = crate::Address::new(word as usize);
    let first = at.load_plain::<u64>();
    at.store_plain::<u64>(7);
    let stored = at.load_plain::<u64>();
    let swapped = at.compare_exchange_u64(7, 9);
    let refused = at.compare_exchange_u64(7, 11);
    let last = at.load_seqcst_u64();
    (first << 32) | (stored << 24) | (swapped << 16) | (refused << 8) | last
}

/// Component::is_class_live on a stand-in object inside an access-violation guard: 1 or 0 its answer, 2 None (no
/// object, unreadable or NULL vtable), 3 the guard took an access violation, 4 another exception.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_is_class_live(object: usize, class_id: c_int) -> c_int {
    let answer = crate::guard::catch(crate::guard::Filter::AccessViolation, || {
        crate::Address::new(object).component().and_then(|component| component.is_class_live(class_id))
    });
    match answer {
        Ok(Some(is)) => c_int::from(is),
        Ok(None) => 2,
        Err(fault) if fault.code == 0xc000_0005 => 3,
        Err(_) => 4,
    }
}

/// image::text_is (base 0) or image::text_is_in(base) of a C string at a 9.00 RVA: 1 the bytes are there, else 0.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_text_is(base: usize, rva900: u32, text: *const c_char) -> c_int {
    // SAFETY: the C test passes a NUL-terminated string literal.
    let text = unsafe { core::ffi::CStr::from_ptr(text) };
    let is = if base == 0 {
        crate::image::text_is(rva900, text)
    } else {
        crate::image::text_is_in(crate::Address::new(base), rva900, text)
    };
    c_int::from(is)
}

/// The function at `entry` called through Address::as_c_fn with six arguments of UI guard shapes (an integer, two
/// strings, two f32, an f64: the last two on the stack); u64::MAX for a NULL entry.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_call_at(
    entry: usize,
    id: u64,
    first: *const c_char,
    second: *const c_char,
    x: f32,
    y: f32,
    z: f64,
) -> u64 {
    type Shape = extern "C" fn(u64, *const c_char, *const c_char, f32, f32, f64) -> u64;
    crate::Address::new(entry).as_c_fn::<Shape>().map_or(u64::MAX, |call| call(id, first, second, x, y, z))
}
