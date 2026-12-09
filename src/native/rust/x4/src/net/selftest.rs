//! What x4/tests/test_x4_net.c drives: every x4::net call on the test's loopback socket and on a closed one; the C
//! test makes the same Windows calls and compares the answers. Small; linked into the DLL as dead code.
use core::ffi::c_int;

use super::Socket;

/// tick_count_ms.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_tick() -> u64 {
    super::tick_count_ms()
}

/// bytes_queued's answer; the count it got into `queued`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_queued(socket: Socket, queued: *mut u32) -> c_int {
    let mut count = crate::ffi::get(queued);
    let answer = super::bytes_queued(socket, &mut count);
    crate::ffi::put(queued, count);
    answer
}

/// last_error.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_error() -> c_int {
    super::last_error()
}

/// The constants by number: 0 FIONREAD, 1 SOCKET_ERROR, 2 WSAEWOULDBLOCK, 3 WSAETIMEDOUT.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_constant(which: c_int) -> c_int {
    match which {
        0 => super::FIONREAD,
        1 => super::SOCKET_ERROR,
        2 => super::WSAEWOULDBLOCK,
        _ => super::WSAETIMEDOUT,
    }
}

/// send_bytes on C's buffer of `length` bytes (`capacity` = the buffer's real size).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_send(socket: Socket, data: *const u8, capacity: usize, length: c_int) -> c_int {
    super::send_bytes(socket, crate::ffi::slice(data, capacity), length)
}

/// recv_bytes into C's buffer of `capacity` bytes with Winsock's `length`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_recv(socket: Socket, buffer: *mut u8, capacity: usize, length: c_int) -> c_int {
    super::recv_bytes(socket, crate::ffi::slice_mut(buffer, capacity), length)
}

/// random_bytes into C's buffer of `n` bytes.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_random(out: *mut u8, n: usize) -> c_int {
    super::random_bytes(crate::ffi::slice_mut(out, n))
}

/// BCRYPT_USE_SYSTEM_PREFERRED_RNG.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_rng_flag() -> u32 {
    super::BCRYPT_USE_SYSTEM_PREFERRED_RNG
}
