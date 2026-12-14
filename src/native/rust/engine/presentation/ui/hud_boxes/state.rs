//! What HUD boxes keeps. UI thread only: player_colours' getElapsedTime hook and slot 10 both run on it.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::{Address, CText, Cell, Flag};

use super::types::{CHUNK_BYTES, ERROR_BYTES, Functions, NO_REF};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Armed for this session (gate.hud_boxes).
    pub armed: Flag,
    /// Off for the session: a failed chunk, call, pin or commit, or a state gone.
    pub off: Flag,
    /// X4LAN_BOXES in the registry of the kept state; NO_REF none.
    pub reference: Cell<i32>,
    /// The target system's lua_State the function lives in (NULL none).
    pub lua: Cell<Opaque>,
    /// The sentinel of the current state carries this.
    pub generation: Cell<u64>,
    /// Kept states that ended (the sentinel's __gc).
    pub closed: Cell<u64>,
    /// Kept states whose memory was gone at a frame.
    pub gone: Cell<u64>,
    /// The step of the last onUpdate call seen.
    pub seen_tick: Cell<u64>,
    /// Chunks run into a target system's environment.
    pub injected: Cell<u64>,
    /// getElapsedTime calls told to us.
    pub notes: Cell<u64>,
    /// Slot 10 calls while armed with a state.
    pub frames: Cell<u64>,
    /// X4LAN_BOXES calls.
    pub calls: Cell<u64>,
    /// Frames on another thread than the UI's.
    pub thread: Cell<u64>,
    /// Frames more than one step after the last onUpdate call.
    pub stale: Cell<u64>,
    /// Frames while the UI could reload (no reload hold).
    pub unheld: Cell<u64>,
    /// Boxes moved.
    pub moved: Cell<u64>,
    /// Calls whose largest move was big.
    pub moves_big: Cell<u64>,
    /// The sum of the moves (pixels).
    pub sum: Cell<f64>,
    /// The largest move (pixels).
    pub max: Cell<f64>,
    /// The last call's largest move (pixels).
    pub last_max: Cell<f64>,
    /// The sum of the squared jitters.
    pub jitter_sq: Cell<f64>,
    /// The largest jitter.
    pub jitter_max: Cell<f64>,
    /// The jitters summed.
    pub jitter_n: Cell<u64>,
    /// The HUD's target elements got by object.
    pub links_up: Cell<u64>,
    /// The HUD's target elements lost by object.
    pub links_down: Cell<u64>,
    /// The HUD's target elements back soon.
    pub links_back: Cell<u64>,
    /// X4's scene update and the camera's pre-pass (resolved at the first frame; tests put their own in).
    pub functions: Cell<Functions>,
    /// Tests only: the scene of a presentation, in place of X4's scene manager.
    pub scene_override: Cell<Option<extern "C" fn(Opaque) -> Address>>,
    /// The pins: 0 unchecked, 1 held, -1 refused.
    pub pins_checked: Cell<i32>,
    /// The step's placement of the measured element is known.
    pub step_valid: Flag,
    /// X4's scene updates run.
    pub commits: Cell<u64>,
    /// Their time summed (microseconds).
    pub commit_us_sum: Cell<u64>,
    /// Their longest time (microseconds).
    pub commit_us_max: Cell<u64>,
    /// Frames without the presentation's scene.
    pub no_scene: Cell<u64>,
    /// Camera pre-passes run.
    pub blocks_n: Cell<u64>,
    /// Gaps between the step's placement and a frame's measured.
    pub gap_n: Cell<u64>,
    /// Of them, big ones.
    pub gap_big: Cell<u64>,
    /// Drawn nodes measured against the frame's projection.
    pub drawn_n: Cell<u64>,
    /// The gaps summed (pixels).
    pub gap_sum: Cell<f64>,
    /// The largest gap (pixels).
    pub gap_max: Cell<f64>,
    /// The drawn offsets summed (pixels).
    pub drawn_sum: Cell<f64>,
    /// The largest drawn offset (pixels).
    pub drawn_max: Cell<f64>,
    /// The biggest box (or the first icon) of the step's frame.
    pub step_element: Cell<Opaque>,
    /// Where the step's script put it.
    pub step_xy: Cell<[f32; 2]>,
    /// The chunk and its NUL (arming).
    pub chunk: Cell<[c_char; CHUNK_BYTES]>,
    /// The chunk's length.
    pub chunk_size: Cell<usize>,
    /// Why it is off or refused, "-" none.
    pub why: Cell<CText>,
    /// Lua's message of the last failure (at most 80 bytes).
    pub error: Cell<[c_char; ERROR_BYTES]>,
}

/// The one state.
pub static STATE: State = State {
    armed: Flag::new(false),
    off: Flag::new(false),
    reference: Cell::new(NO_REF),
    lua: Cell::new(Opaque::NULL),
    generation: Cell::new(0),
    closed: Cell::new(0),
    gone: Cell::new(0),
    seen_tick: Cell::new(0),
    injected: Cell::new(0),
    notes: Cell::new(0),
    frames: Cell::new(0),
    calls: Cell::new(0),
    thread: Cell::new(0),
    stale: Cell::new(0),
    unheld: Cell::new(0),
    moved: Cell::new(0),
    moves_big: Cell::new(0),
    sum: Cell::new(0.0),
    max: Cell::new(0.0),
    last_max: Cell::new(0.0),
    jitter_sq: Cell::new(0.0),
    jitter_max: Cell::new(0.0),
    jitter_n: Cell::new(0),
    links_up: Cell::new(0),
    links_down: Cell::new(0),
    links_back: Cell::new(0),
    functions: Cell::new(Functions { update: None, blocks: None }),
    scene_override: Cell::new(None),
    pins_checked: Cell::new(0),
    step_valid: Flag::new(false),
    commits: Cell::new(0),
    commit_us_sum: Cell::new(0),
    commit_us_max: Cell::new(0),
    no_scene: Cell::new(0),
    blocks_n: Cell::new(0),
    gap_n: Cell::new(0),
    gap_big: Cell::new(0),
    drawn_n: Cell::new(0),
    gap_sum: Cell::new(0.0),
    gap_max: Cell::new(0.0),
    drawn_sum: Cell::new(0.0),
    drawn_max: Cell::new(0.0),
    step_element: Cell::new(Opaque::NULL),
    step_xy: Cell::new([0.0; 2]),
    chunk: Cell::new([0; CHUNK_BYTES]),
    chunk_size: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    error: Cell::new([0; ERROR_BYTES]),
};
