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

/// open_udp.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_open() -> Socket {
    super::open_udp()
}

/// bind_to C's address.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_bind(socket: Socket, at: *const super::SocketAddress) -> c_int {
    super::bind_to(socket, &crate::ffi::get(at))
}

/// local_address (`peer` 0) or peer_address (`peer` 1) into C's address and length.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_names(
    peer: c_int,
    socket: Socket,
    at: *mut super::SocketAddress,
    n: *mut c_int,
) -> c_int {
    let mut address = crate::ffi::get(at);
    let mut length = crate::ffi::get(n);
    let answer = if peer != 0 {
        super::peer_address(socket, &mut address, &mut length)
    } else {
        super::local_address(socket, &mut address, &mut length)
    };
    crate::ffi::put(at, address);
    crate::ffi::put(n, length);
    answer
}

/// send_to from C's buffer of `capacity` bytes.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_send_to(
    socket: Socket,
    data: *const u8,
    capacity: usize,
    length: c_int,
    to: *const super::SocketAddress,
) -> c_int {
    super::send_to(socket, crate::ffi::slice(data, capacity), length, &crate::ffi::get(to))
}

/// recv_from into C's buffer of `capacity` bytes, the sender into C's address and length.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_recv_from(
    socket: Socket,
    buffer: *mut u8,
    capacity: usize,
    length: c_int,
    from: *mut super::SocketAddress,
    n: *mut c_int,
) -> c_int {
    let mut address = crate::ffi::get(from);
    let mut size = crate::ffi::get(n);
    let answer =
        super::recv_from(socket, crate::ffi::slice_mut(buffer, capacity), length, &mut address, &mut size);
    crate::ffi::put(from, address);
    crate::ffi::put(n, size);
    answer
}

/// close.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_close(socket: Socket) -> c_int {
    super::close(socket)
}

/// wait_readable over `a` then `b`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_wait(
    top: c_int,
    a: Socket,
    b: Socket,
    seconds: i32,
    microseconds: i32,
) -> c_int {
    super::wait_readable(top, &[a, b], &super::TimeValue { seconds, microseconds })
}

/// environment_variable into C's buffer of `size` bytes.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_env(name: *const core::ffi::c_char, out: *mut u8, size: u32) -> u32 {
    let name = crate::ffi::cstr(name).expect("name");
    let mut text = [0u8; 256];
    text[..name.len()].copy_from_slice(name);
    let name = core::ffi::CStr::from_bytes_until_nul(&text).expect("name");
    super::environment_variable(name, crate::ffi::slice_mut(out, size as usize))
}

/// SocketAddress::ipv4 into C's address.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_net_address(ip: u32, port: u16, out: *mut super::SocketAddress) {
    crate::ffi::put(out, super::SocketAddress::ipv4(ip, port));
}
