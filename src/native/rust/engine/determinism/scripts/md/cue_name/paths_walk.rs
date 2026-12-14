//! The path of a static cue (C's cue_path_with and its helpers cue_encode, cue_fnv, cue_slot_with, cue_path_put):
//! every level an MD::Cue (the vtable given), a static cue (its definition is itself) of the same script, up to its
//! root; then the script's name and each level's own name from the root down, a nameless level below the root named
//! "#<slot>" by its slot among its parent's sub-cues. The key is the FNV-1a 64 of the raw text ("." hashed as its own
//! step); the text is percent-encoded. Neither holds an address. The script RNG's cue identity and the hot join's
//! static key: every check, its order and every byte as C's.
use super::strings_read::{cue_string, read_slice, read_to};
use super::types::{
    BAD_LEVEL, BAD_SCRIPT, BAD_SLOT, BAD_STRING, DEF, FNV_BASIS, FNV_PRIME, LEVELS, NAME, NAME_MAX,
    NAMELESS_ROOT, PARENT, Path, ReadFn, SCRIPT, SCRIPT_NAME, SLOT_MAX, SLOTS, TOO_DEEP, TOO_LONG,
};

/// The percent-encoding's digits.
const HEX: &[u8; 16] = b"0123456789abcdef";
/// Sub-cue slots read at a time.
const CHUNK: usize = 64;
/// The slot search: the vector is unreadable.
const SLOT_UNREADABLE: i64 = -2;
/// The slot search: the cue is not among the slots.
const SLOT_ABSENT: i64 = -1;

/// A byte the encoding keeps as it is: letters, digits, '_', '.', '-'.
fn kept(c: u8) -> bool {
    c.is_ascii_alphanumeric() || c == b'_' || c == b'.' || c == b'-'
}

/// `raw` percent-encoded into `out` with its NUL: the length, None when `out` is too small (C's cue_encode; what
/// fitted before is written, as C's).
pub fn encode(raw: &[u8], out: &mut [u8]) -> Option<usize> {
    let capacity = out.len();
    let mut used = 0;
    for &c in raw {
        if kept(c) {
            if used + 1 >= capacity {
                return None;
            }
            out[used] = c;
            used += 1;
        } else {
            if used + 3 >= capacity {
                return None;
            }
            out[used] = b'%';
            out[used + 1] = HEX[usize::from(c >> 4)];
            out[used + 2] = HEX[usize::from(c & 15)];
            used += 3;
        }
    }
    if used >= capacity {
        return None;
    }
    out[used] = 0;
    Some(used)
}

/// FNV-1a 64 of `text` from `h` (C's cue_fnv).
pub fn fnv(h: u64, text: &[u8]) -> u64 {
    text.iter().fold(h, |h, &c| (h ^ u64::from(c)).wrapping_mul(FNV_PRIME))
}

/// `item`'s position among the slots of the vector {begin, end} at `at`, every slot counted: SLOT_ABSENT or
/// SLOT_UNREADABLE; `count` the vector's length (0 when unreadable) (C's cue_slot_with).
fn slot_of(read: ReadFn, at: usize, item: usize, count: &mut u32) -> i64 {
    let mut bounds = [0usize; 2];
    *count = 0;
    if at == 0
        || !read_to(read, at, &mut bounds)
        || bounds[1] < bounds[0]
        || (bounds[1] - bounds[0]) % 8 != 0
        || (bounds[1] - bounds[0]) / 8 > SLOT_MAX
    {
        return SLOT_UNREADABLE;
    }
    let n = ((bounds[1] - bounds[0]) / 8) as u32;
    let mut i = 0u32;
    while i < n {
        let mut chunk = [0usize; CHUNK];
        let m = (n - i).min(CHUNK as u32) as usize;
        if !read_slice(read, bounds[0].wrapping_add(i as usize * 8), &mut chunk[..m]) {
            return SLOT_UNREADABLE;
        }
        if let Some(j) = chunk[..m].iter().position(|&slot| slot == item) {
            *count = n;
            return i64::from(i) + j as i64;
        }
        i += m as u32;
    }
    *count = n;
    SLOT_ABSENT
}

/// "." (unless the script's name: `dot` false) and `name` encoded at `text[*used..]` (C's cue_path_put).
fn put(text: &mut [u8], used: &mut usize, name: &[u8], dot: bool) -> bool {
    if dot {
        if *used + 1 >= text.len() {
            return false;
        }
        text[*used] = b'.';
        *used += 1;
        text[*used] = 0;
    }
    match encode(name, &mut text[*used..]) {
        Some(put) => {
            *used += put;
            true
        }
        None => false,
    }
}

/// "#<slot>" into `name` (C's snprintf "#%lld"): its length.
fn slot_name(slot: i64, name: &mut [u8]) -> usize {
    let mut digits = [0u8; 20];
    let mut rest = slot.unsigned_abs();
    let mut n = 0;
    loop {
        digits[n] = b'0' + (rest % 10) as u8;
        n += 1;
        rest /= 10;
        if rest == 0 {
            break;
        }
    }
    name[0] = b'#';
    for (k, &d) in digits[..n].iter().rev().enumerate() {
        name[1 + k] = d;
    }
    name[1 + n] = 0;
    1 + n
}

/// The path of the static cue `s` (C's cue_path_with): true with `p.key` (given `text`: the encoded text, its NUL,
/// `p.length`; an empty one is refused TOO_LONG); false with `p.check` and the fields that check read.
pub fn path_with(read: ReadFn, vtable: usize, s: usize, mut text: Option<&mut [u8]>, p: &mut Path) -> bool {
    let mut chain = [0usize; LEVELS];
    let mut cur = s;
    let mut depth = 0usize;
    let mut name = [0u8; NAME_MAX];
    let mut size = 0u64;
    let mut used = 0usize;
    *p = Path { cue: s, ..Path::default() };
    if let Some(text) = text.as_deref_mut() {
        if text.is_empty() {
            p.check = TOO_LONG;
            return false;
        }
        text[0] = 0;
    }
    if !read_to(read, s.wrapping_add(SCRIPT), &mut p.script) || p.script == 0 {
        p.check = BAD_SCRIPT;
        return false;
    }
    loop {
        let (mut vt, mut def, mut own, mut parent) = (0usize, 0usize, 0usize, 0usize);
        if depth == LEVELS {
            p.check = TOO_DEEP;
            p.at = cur;
            p.depth = depth as u32;
            return false;
        }
        if !read_to(read, cur, &mut vt)
            || vt != vtable
            || !read_to(read, cur.wrapping_add(DEF), &mut def)
            || def != cur
            || !read_to(read, cur.wrapping_add(SCRIPT), &mut own)
            || own != p.script
            || !read_to(read, cur.wrapping_add(PARENT), &mut parent)
        {
            p.check = BAD_LEVEL;
            p.at = cur;
            p.depth = depth as u32;
            p.vtable = vt;
            p.def = def;
            p.own = own;
            return false;
        }
        chain[depth] = cur;
        depth += 1;
        if parent == 0 {
            break;
        }
        cur = parent;
    }
    let mut n = cue_string(read, p.script.wrapping_add(SCRIPT_NAME), &mut name, &mut size);
    if n <= 0 {
        p.check = BAD_SCRIPT;
        p.size = size;
        return false;
    }
    let mut h = fnv(FNV_BASIS, &name[..n as usize]);
    if let Some(text) = text.as_deref_mut()
        && !put(text, &mut used, &name[..n as usize], false)
    {
        p.check = TOO_LONG;
        p.at = p.script;
        p.depth = depth as u32;
        return false;
    }
    for i in (0..depth).rev() {
        // the root first
        n = cue_string(read, chain[i].wrapping_add(NAME), &mut name, &mut size);
        if n < 0 {
            p.check = BAD_STRING;
            p.at = chain[i];
            p.size = size;
            return false;
        }
        if n == 0 {
            if i + 1 == depth {
                p.check = NAMELESS_ROOT;
                p.at = chain[i];
                p.depth = depth as u32;
                return false;
            }
            let mut slots = 0u32;
            let slot = slot_of(read, chain[i + 1].wrapping_add(SLOTS), chain[i], &mut slots);
            if slot < 0 {
                p.check = BAD_SLOT;
                p.at = chain[i];
                p.parent = chain[i + 1];
                p.slots = slots;
                p.why = slot as i32;
                return false;
            }
            n = slot_name(slot, &mut name) as i32;
        }
        let raw = &name[..n as usize];
        h = fnv(fnv(h, b"."), raw);
        if let Some(text) = text.as_deref_mut()
            && !put(text, &mut used, raw, true)
        {
            p.check = TOO_LONG;
            p.at = chain[i];
            p.depth = depth as u32;
            return false;
        }
    }
    p.key = h;
    p.length = used;
    true
}
