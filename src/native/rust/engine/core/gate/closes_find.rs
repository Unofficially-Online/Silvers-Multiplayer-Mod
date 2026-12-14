//! A close of X4's window waiting in the main thread's queue while the gate holds it: the gate's waits stop
//! (6) and X4 closes as ever. WM_QUIT, WM_CLOSE, the taskbar's Close, a click on the close button, Alt+F4;
//! every message is peeked, never removed (asked of C: the queue is the thread's own).
use super::c_api;
use super::types::{
    HTCLOSE, KEY_ALT_DOWN, SC_CLOSE, VK_F4, WM_CLOSE, WM_NCLBUTTONDOWN, WM_NCLBUTTONUP, WM_QUIT,
    WM_SYSCOMMAND, WM_SYSKEYDOWN, WM_SYSKEYUP,
};

/// The window-menu bits the system keeps for itself in a WM_SYSCOMMAND's wParam.
const SYSCOMMAND_MASK: u64 = 0xfff0;

/// C's closed_window: a close of the window is queued (see the module's comment).
pub fn close_find() -> bool {
    if c_api::peek(WM_QUIT).is_some() || c_api::peek(WM_CLOSE).is_some() {
        return true;
    }
    if c_api::peek(WM_SYSCOMMAND).is_some_and(|(command, _)| command & SYSCOMMAND_MASK == SC_CLOSE) {
        return true;
    }
    // A click: the button let go on Close after it went down there.
    if c_api::peek(WM_NCLBUTTONUP).is_some_and(|(hit, _)| hit == HTCLOSE)
        && c_api::peek(WM_NCLBUTTONDOWN).is_some_and(|(hit, _)| hit == HTCLOSE)
    {
        return true;
    }
    (WM_SYSKEYDOWN..=WM_SYSKEYUP).any(|kind| {
        c_api::peek(kind).is_some_and(|(key, context)| key == VK_F4 && context & KEY_ALT_DOWN != 0)
    })
}
