//! A node's resource area on a word from its position (C's rc_fill_area_tls, rc_fill_area (stub 42)) and the
//! render pass's refresh (C's rc_fill_render_refresh, stub 43). The area call seeds X4's thread random word from
//! the node's position alone, so whatever walks the dirty fields, on whichever thread, draws the same; the word
//! the thread had is put back after. Threads: the render pass or the fill on the UI thread.
use core::ffi::{c_char, c_uint};

use x4::c::Opaque;
use x4::data::thread_state;
use x4::{Address, lockstep, tls};

use super::super::c_api::stub_count;
use super::super::state::STATE;
use super::super::types::{FILL_AREA_CALL, FILL_AREA_DOMAIN, FILL_REFRESH_CALL};
use super::field_fill_calls::FillCalls;

/// The area call's arguments after the sector and the position (C's wares, a, b, c, d, e, factor).
#[derive(Clone, Copy)]
pub struct AreaArgs {
    /// The wares.
    pub wares: Opaque,
    /// The four byte flags a..d.
    pub flags: [c_char; 4],
    /// The word e.
    pub e: c_uint,
    /// The factor out.
    pub factor: Address,
}

/// X4's resource area of `pos` in `sector`; with a thread block `tls` its random word (+0x318) is the position's
/// for the call and the caller's again after (C's rc_fill_area_tls).
pub fn area_tls(tls: Address, sector: Opaque, pos: Address, args: AreaArgs) -> Opaque {
    let area = FillCalls::now().area.expect("rc_fill_calls().area");
    let [a, b, c, d] = args.flags;
    let call = || area(sector, pos.as_c().cast(), args.wares, a, b, c, d, args.e, args.factor.as_c().cast());
    if tls.is_null() {
        return call();
    }
    let bits = pos.load_plain::<[u32; 3]>();
    let word = lockstep::seed(
        FILL_AREA_DOMAIN,
        (u64::from(bits[0]) << 32) | u64::from(bits[1]),
        u64::from(bits[2]),
        0,
        0,
        0,
    );
    let at = tls.offset(thread_state::RNG_STATE);
    let saved = at.load_plain::<u64>();
    at.store_plain(word);
    let answer = call();
    at.store_plain(saved);
    answer
}

/// Stub 42 (0xee6d32 in the refresh 0xee6a80): the resource area on this thread's X4 block (C's rc_fill_area).
pub fn area(sector: Opaque, pos: Address, args: AreaArgs) -> Opaque {
    stub_count(FILL_AREA_CALL);
    area_tls(tls::x4_block(), sector, pos, args)
}

/// Stub 43 (0xeeb98a in the render pass 0xeeb650): X4's refresh of `entry`, skipped while the fill runs ('view'):
/// it has refreshed this frame's already (C's rc_fill_render_refresh).
pub fn render_refresh(entry: Opaque) {
    stub_count(FILL_REFRESH_CALL);
    if STATE.fill_view.get() == 0 {
        FillCalls::now().refresh.expect("rc_fill_calls().refresh")(entry);
    }
}
