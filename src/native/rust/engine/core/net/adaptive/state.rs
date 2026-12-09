//! What protocol 5 keeps. The main thread (the gate's frame) writes and reads everything; adapt_reset and the
//! configuration run on the UI thread before the start, the status and Lua reads there without a lock (as C).
//! The variables C neighbours declare before this module (wire_adaptive, adapt_source, adapt_source_set,
//! adapt_ready, adapt_replay) stay C's (adaptive/c_shared.h) and are reached through c_api.rs.
use core::ffi::{c_char, c_int, c_uint};

use x4::{CText, Cell};

use crate::core::net::wire::BLOB_ROW_BYTES;

use super::types::{CLIENTS, Copies, ENTRIES, Entry, FWD_RING, FWD_TOP_FIRST, Permit, RING, Run};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The schedule: entry of epoch e+1 in slot e % ENTRIES (adopt; read everywhere, the Lua plan too).
    pub entries: Cell<[Entry; ENTRIES as usize]>,
    /// The permits held for ticks not run yet, slot tick % RING (receive_permit, take).
    pub permits: Cell<[Permit; RING]>,
    /// The blobs of the permit being parsed (wire's gate_permit_blobs writes them; receive_permit).
    pub scratch: Cell<[[c_char; BLOB_ROW_BYTES]; CLIENTS]>,
    /// Forwarded copies by proposal tick, slot source % FWD_RING (receive_copy, take).
    pub copies: Cell<[Copies; FWD_RING as usize]>,
    /// Ticks run on copies, waiting for their permits, slot tick % RING (take, receive_permit).
    pub runs: Cell<[Run; RING]>,
    /// tick+1 of a confirmed tick, slot tick % RING (0 = none; confirm).
    pub confirmed: Cell<[u64; RING]>,
    /// The largest window this client follows, 1..8 (configure, UI thread before the start).
    pub kmax: Cell<c_uint>,
    /// Schedule entries held (adopt).
    pub epoch: Cell<c_uint>,
    /// The slots the relay dropped so far, bit i = slot i+1 (take).
    pub dropped_mask: Cell<c_uint>,
    /// 1 once an entry changed the pilot delay with the lag (adopt).
    pub follows: Cell<c_int>,
    /// The next non-quiet proposal tick a permit must carry (take).
    pub cursor: Cell<u64>,
    /// The performance counter when the relay socket was last found empty (drain, wait, reset).
    pub empty_qpc: Cell<i64>,
    /// 1 when the client runs on forwarded copies (gate.adaptive_forward, UI thread before the start).
    pub forward: Cell<c_int>,
    /// W = k+m, the forwarding window: 8, or what the relay grants (NGFWDW, at most 16).
    pub forward_top: Cell<c_uint>,
    /// F, the newest tick whose permit was taken or matched with all before it (confirm).
    pub final_tick: Cell<u64>,
    /// Ticks run on copies (take).
    pub copy_runs: Cell<u64>,
    /// Ticks run on copies whose permit matched (receive_permit).
    pub copies_checked: Cell<u64>,
    /// Copies kept (receive_copy).
    pub copies_received: Cell<u64>,
    /// Identical copies received again (receive_copy).
    pub copy_duplicates: Cell<u64>,
    /// Copies outside the ring's window (receive_copy).
    pub copies_stale: Cell<u64>,
    /// Forwarding hellos sent (send_hellos).
    pub hellos: Cell<u64>,
    /// Pings answered (read_datagram).
    pub pings: Cell<u64>,
    /// Gap permits taken (take).
    pub gaps: Cell<u64>,
    /// Waits that found nothing (wait).
    pub idle: Cell<u64>,
    /// Reports sent again (resend_overdue).
    pub resends: Cell<u64>,
    /// Permits for ticks already run (receive_permit).
    pub stale: Cell<u64>,
    /// Identical copies of held permits (receive_permit).
    pub duplicates: Cell<u64>,
    /// The farthest a held permit was ahead of the completed tick, in ticks (receive_permit).
    pub ahead_max_ticks: Cell<u64>,
    /// Why the last refusal happened ("none" until one; every refusal).
    pub why: Cell<CText>,
    /// Journal replay: permits whose own slot differed from the sealed proposal (receive_permit).
    pub replay_own: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    entries: Cell::new([Entry::EMPTY; ENTRIES as usize]),
    permits: Cell::new([Permit::EMPTY; RING]),
    scratch: Cell::new([[0; BLOB_ROW_BYTES]; CLIENTS]),
    copies: Cell::new([Copies::EMPTY; FWD_RING as usize]),
    runs: Cell::new([Run::EMPTY; RING]),
    confirmed: Cell::new([0; RING]),
    kmax: Cell::new(0),
    epoch: Cell::new(0),
    dropped_mask: Cell::new(0),
    follows: Cell::new(0),
    cursor: Cell::new(0),
    empty_qpc: Cell::new(0),
    forward: Cell::new(0),
    forward_top: Cell::new(FWD_TOP_FIRST),
    final_tick: Cell::new(0),
    copy_runs: Cell::new(0),
    copies_checked: Cell::new(0),
    copies_received: Cell::new(0),
    copy_duplicates: Cell::new(0),
    copies_stale: Cell::new(0),
    hellos: Cell::new(0),
    pings: Cell::new(0),
    gaps: Cell::new(0),
    idle: Cell::new(0),
    resends: Cell::new(0),
    stale: Cell::new(0),
    duplicates: Cell::new(0),
    ahead_max_ticks: Cell::new(0),
    why: Cell::new(CText::of(c"none")),
    replay_own: Cell::new(0),
};
