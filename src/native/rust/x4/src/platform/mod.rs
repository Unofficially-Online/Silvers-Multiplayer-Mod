//! The operating system under the core, for the builds that are not Windows (native Linux X4).
//!
//! On Windows every system call of the core is a Win32 import declared next to its use (`extern "system"` blocks
//! in os.rs, thread.rs, sync.rs, tls.rs, net.rs, ...); those blocks are `#[cfg(windows)]` and the Windows build is
//! the same code as before. On Linux the same names come from `win32`: each one does what the core asks of the
//! Win32 call on top of the C library and Linux system calls, with Windows' answers (handles, error codes, 100 ns
//! units, Winsock's fd_set), so the core above it reads the same on both systems.
//!
//! What has no Linux counterpart yet (thread suspension and contexts, vectored exception handlers, .pdata unwinding,
//! file mappings, device control) REFUSES: the call fails with ERROR_CALL_NOT_IMPLEMENTED, the way a Windows call
//! fails, so a caller that needs it stops loudly instead of running without it.

pub(crate) mod crt;
pub(crate) mod libc;
pub(crate) mod selftest;
pub(crate) mod sha256;
pub(crate) mod win32;
