//! One site's stub: cmp dword [lock+0x10],-1; jne set; inc [spared]; mov eax,1; ret; set: inc [signalled];
//! jmp [SetEvent]. The stubs use no stack (C: tsig_put32, tsig_write_stub).
use x4::data::component_view_cache::global::LOCK;
use x4::image;

use super::types::{LOCK_COUNT, R14, SET_EVENT, SIGNALLED, SPARED, STRIDE, TESTS, VIEW};

/// A stub's bytes as they are written, with their address.
struct Stub {
    /// Where the stub starts.
    start: usize,
    /// The bytes (int3 where nothing is written).
    bytes: [u8; STRIDE],
    /// The next byte's index.
    n: usize,
}

impl Stub {
    /// One byte more.
    fn push(&mut self, byte: u8) {
        self.bytes[self.n] = byte;
        self.n += 1;
    }

    /// Bytes more.
    fn extend(&mut self, bytes: &[u8]) {
        for &b in bytes {
            self.push(b);
        }
    }

    /// A rel32 to `target`, counted from the byte behind it (C's tsig_put32).
    fn put32(&mut self, target: usize) {
        let d = target.wrapping_sub(self.start + self.n + 4) as i32;
        self.extend(&d.to_le_bytes());
    }
}

/// The stub for a site whose lock is of `kind`, to stand at `start`, counting into the record at `live`.
pub fn stub_bytes(kind: u32, start: usize, live: usize) -> [u8; STRIDE] {
    let mut s = Stub { start, bytes: [0xcc; STRIDE], n: 0 };
    if kind == VIEW {
        // cmp dword [rip + the section's LockCount],-1: the displacement counts from the byte behind the -1
        let lock_count = image::address(LOCK.rva).value() + LOCK_COUNT;
        let d = (lock_count as isize).wrapping_sub((start + 7) as isize) as i32;
        s.extend(&[0x83, 0x3d]);
        s.extend(&d.to_le_bytes());
        s.push(0xff);
    } else {
        let n = if kind >= R14 { 5 } else { 4 };
        s.extend(&TESTS[kind as usize][..n]);
    }
    s.extend(&[0x75, 13, 0x48, 0xff, 0x05]);
    s.put32(live + SPARED);
    s.extend(&[0xb8, 1, 0, 0, 0, 0xc3, 0x48, 0xff, 0x05]);
    s.put32(live + SIGNALLED);
    s.extend(&[0xff, 0x25]);
    s.put32(live + SET_EVENT);
    s.bytes
}
