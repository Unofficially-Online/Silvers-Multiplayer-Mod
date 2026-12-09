//! The few Windows network and clock calls the net lane's Rust makes (Winsock 2 and kernel32), declared by hand: the
//! C unit's link already brings ws2_32 and kernel32. Written by the net lane (RESHAPE\CORE-REQUESTS.md "net:
//! x4::crypto and x4::net"). A socket is C's SOCKET value, passed through unchanged; answers are Winsock's own.

mod selftest;

/// C's `SOCKET` (an unsigned pointer-sized handle value).
pub type Socket = usize;

/// `FIONREAD` of winsock2.h: ioctlsocket's "bytes waiting to be read" request (`_IOR('f', 127, u_long)`).
pub const FIONREAD: i32 = 0x4004_667f;
/// `SOCKET_ERROR` of winsock2.h: a failed call's answer.
pub const SOCKET_ERROR: i32 = -1;
/// `WSAEWOULDBLOCK` of winsock2.h: a non-blocking call found nothing to do.
pub const WSAEWOULDBLOCK: i32 = 10035;
/// `WSAETIMEDOUT` of winsock2.h: a blocking call's time-out ran out.
pub const WSAETIMEDOUT: i32 = 10060;

/// `BCRYPT_USE_SYSTEM_PREFERRED_RNG` of bcrypt.h: BCryptGenRandom with the system's generator (no handle).
pub const BCRYPT_USE_SYSTEM_PREFERRED_RNG: u32 = 0x0000_0002;

unsafe extern "system" {
    fn GetTickCount64() -> u64;
    fn ioctlsocket(socket: Socket, command: i32, argument: *mut u32) -> i32;
    fn WSAGetLastError() -> i32;
    fn send(socket: Socket, data: *const u8, length: i32, flags: i32) -> i32;
    fn recv(socket: Socket, buffer: *mut u8, length: i32, flags: i32) -> i32;
    fn BCryptGenRandom(algorithm: *mut core::ffi::c_void, buffer: *mut u8, length: u32, flags: u32) -> i32;
}

/// GetTickCount64: milliseconds since Windows started.
#[inline]
pub fn tick_count_ms() -> u64 {
    // SAFETY: no arguments.
    unsafe { GetTickCount64() }
}

/// `ioctlsocket(socket, FIONREAD, queued)`: 0 with the bytes waiting in `queued`, or SOCKET_ERROR (then
/// `last_error` says why and `queued` is as Winsock left it).
#[inline]
pub fn bytes_queued(socket: Socket, queued: &mut u32) -> i32 {
    // SAFETY: Winsock checks the socket value; it writes one u_long through the exclusive reference.
    unsafe { ioctlsocket(socket, FIONREAD, queued) }
}

/// WSAGetLastError: this thread's last Winsock error.
#[inline]
pub fn last_error() -> i32 {
    // SAFETY: no arguments.
    unsafe { WSAGetLastError() }
}

/// `send(socket, data, length, 0)` (C passes its size_t length cast to int: `length` is that int, at most
/// `data.len()` when positive): the bytes sent, or SOCKET_ERROR (then `last_error` says why).
#[inline]
pub fn send_bytes(socket: Socket, data: &[u8], length: i32) -> i32 {
    assert!(
        usize::try_from(length).map_or(true, |n| n <= data.len()),
        "x4::net::send_bytes: length past the data"
    );
    // SAFETY: Winsock reads at most `length` bytes of `data` (checked above; a negative length reads nothing).
    unsafe { send(socket, data.as_ptr(), length, 0) }
}

/// `recv(socket, buffer, capacity, 0)` (C's int capacity, at most `buffer.len()` when positive): the bytes
/// received, 0 at an orderly close, or SOCKET_ERROR (then `last_error` says why; a datagram larger than `capacity`
/// is cut and answered SOCKET_ERROR with WSAEMSGSIZE, as Winsock does).
#[inline]
pub fn recv_bytes(socket: Socket, buffer: &mut [u8], capacity: i32) -> i32 {
    assert!(
        usize::try_from(capacity).map_or(true, |n| n <= buffer.len()),
        "x4::net::recv_bytes: capacity past the buffer"
    );
    // SAFETY: Winsock writes at most `capacity` bytes into `buffer` (checked above; a negative capacity writes none).
    unsafe { recv(socket, buffer.as_mut_ptr(), capacity, 0) }
}

/// `BCryptGenRandom(NULL, out, length, BCRYPT_USE_SYSTEM_PREFERRED_RNG)` over all of `out` (C's ULONG length: at
/// most 4 GiB, the caller refuses more): the NTSTATUS (>= 0 success).
#[inline]
pub fn random_bytes(out: &mut [u8]) -> i32 {
    let length = u32::try_from(out.len()).expect("x4::net::random_bytes: over 4 GiB");
    // SAFETY: the system generator fills exactly `length` bytes of `out`; no algorithm handle with this flag.
    unsafe {
        BCryptGenRandom(core::ptr::null_mut(), out.as_mut_ptr(), length, BCRYPT_USE_SYSTEM_PREFERRED_RNG)
    }
}
