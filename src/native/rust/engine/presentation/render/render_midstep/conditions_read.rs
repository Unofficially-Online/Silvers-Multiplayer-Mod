//! The conditions X4 draws under (C's conditions.h): rendering on and no graphics change pending, Streamline's
//! state and frame token, frame generation, the CPU throttle. Every read of X4's memory is the gate's guarded read
//! where C reads with read_local; the frame token's two plain accesses and X4's two calls are C's.
use x4::data::{app, frame, frame_generation, graphics, move_worker, streamline};
use x4::facts::Global;
use x4::{Address, image, mem};

use super::state::STATE;

/// slGetNewFrameToken: (the token's slot, NULL) -> an error code (C's new_token_fn).
type NewTokenFn = extern "C" fn(*mut u8, *const u8) -> i32;
/// A token's first virtual function, called with the token (C's `vt[0](token)`).
type TokenFn = extern "C" fn(*mut u8);

/// A byte of X4's image, 0 when unreadable (C's rmid_byte).
fn byte(global: &Global) -> u8 {
    let mut b = 0u8;
    mem::read_into(image::p(global.rva), &mut b);
    b
}

/// The frame object FrameTick takes (C's rmid_frame_object); as read_local left it when unreadable.
pub fn frame_object() -> Address {
    let mut f = 0usize;
    mem::read_into(image::p(frame::global::OBJECT.rva), &mut f);
    Address::new(f)
}

/// X4 would draw this frame as the midstep replays it: rendering on, no graphics change pending, a MoveWorker
/// (C's rmid_gfx_ok).
pub fn gfx_ok(frame: Address) -> bool {
    !frame.is_null()
        && mem::read::<u8>(frame.offset(frame::proposed::RENDER_FLAG).as_c())
            .is_some_and(|render| render != 0)
        && image::read_global::<u32>(&graphics::global::PENDING_FLAGS)
            .is_some_and(|flags| flags & graphics::proposed::PENDING_CHANGE == 0)
        && image::read_global::<usize>(&move_worker::global::INSTANCE).is_some_and(|worker| worker != 0)
}

/// Streamline's state block, its bytes 0, 3, 4 and 5 kept for the status (C's rmid_streamline); None when
/// Streamline has none or it is unreadable.
pub fn streamline_state() -> Option<Address> {
    let helper = image::read_global::<usize>(&streamline::global::HELPER).filter(|&h| h != 0)?;
    let inner =
        mem::read_at::<usize>(helper as *const u8, streamline::proposed::HELPER_STATE).filter(|&i| i != 0)?;
    let b = mem::read::<[u8; 6]>(inner as *const u8)?;
    STATE.sl_bytes.set([b[0], b[3], b[4], b[5]]);
    Some(Address::new(inner))
}

/// FrameTick's Reflex sleep and DLSS-G paths, or AMD's frame generation: no midstep frame (C's rmid_streamline_on).
/// Streamline merely on is fine: the midstep's draw takes a new frame token first, as FrameTick does.
pub fn streamline_on() -> bool {
    let inner = streamline_state();
    let sl = STATE.sl_bytes.get();
    if inner.is_some() && sl[0] != 0 && sl[1] != 0 && sl[2] != 0 {
        return true;
    }
    image::read_global::<usize>(&frame_generation::global::INSTANCE).filter(|&fg| fg != 0).is_some_and(|fg| {
        mem::read_at::<u8>(fg as *const u8, frame_generation::proposed::ON)
            .is_some_and(|generating| generating != 0)
    })
}

/// FrameTick's start for the midstep's frame (main thread; C's rmid_frame_token): with Streamline on, a new token
/// (an error only counted), its first virtual function called, and the byte that has RenderView tag the frame.
pub fn frame_token() {
    let Some(inner) = streamline_state() else {
        return;
    };
    if STATE.sl_bytes.get()[0] == 0 {
        return;
    }
    let new_token = image::read_global::<usize>(&streamline::global::GET_NEW_FRAME_TOKEN)
        .and_then(|f| Address::new(f).as_c_fn::<NewTokenFn>());
    let Some(new_token) = new_token else {
        STATE.token_errors.set(STATE.token_errors.get().wrapping_add(1));
        return;
    };
    let slot = inner.offset(streamline::proposed::STATE_FRAME_TOKEN);
    if new_token(slot.as_c(), core::ptr::null()) != 0 {
        STATE.token_errors.set(STATE.token_errors.get().wrapping_add(1));
    }
    let token = Address::new(slot.load_plain::<usize>());
    if !token.is_null() {
        let vt = Address::new(token.load_plain::<usize>());
        if !vt.is_null()
            && let Some(first) = Address::new(vt.load_plain::<usize>()).as_c_fn::<TokenFn>()
        {
            first(token.as_c());
        }
    }
    inner.offset(streamline::proposed::STATE_FRAME_TAG).store_plain::<u8>(1);
    STATE.tokens.set(STATE.tokens.get().wrapping_add(1));
}

/// X4 throttles: the CPU throttle on and the app inactive or suspended (C's rmid_throttled).
pub fn throttled() -> bool {
    byte(&app::global::CPU_THROTTLE_ENABLED) != 0
        && (byte(&app::global::ACTIVE) == 0 || byte(&app::global::SUSPENDED) != 0)
}
