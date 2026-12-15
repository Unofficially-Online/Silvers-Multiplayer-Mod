//! Values shared with the native sound comparison fixture.
/// Voices in one answer at most.
pub const LIMIT: usize = 64;
/// Tree nodes one walk visits at most.
pub const WALK_LIMIT: usize = 4096;
/// Bytes of a definition name kept in a record.
pub const NAME: usize = 40;
/// Sound classes whose volumes the census reads.
pub const CLASSES: usize = 21;
/// Floats of a distance curve read (four points).
pub const POINTS: usize = 8;

/// A completed record. The trailing bytes make the native eight-byte alignment explicit.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Voice {
    /// The emitter component's runtime ID, 0 for none.
    pub emitter: u64,
    /// OpenAL's gain of the source, -1 when unavailable.
    pub gain: f32,
    /// The voice's attenuation factor.
    pub att: f32,
    /// The voice's volume factor.
    pub vol: f32,
    /// The voice's variation factor.
    pub var: f32,
    /// The voice's fade factor.
    pub fade: f32,
    /// Distance of the source from the listener, -1 when unavailable.
    pub pos: f32,
    /// The gain after the definition's distance curve, -1 when unavailable.
    pub eff: f32,
    /// The voice's flag word.
    pub flags: u32,
    /// The voice's play state.
    pub state: u32,
    /// The voice's positional mode (1 positional).
    pub mode: u32,
    /// 2 for a 2D voice, 3 for a 3D voice.
    pub dim: u8,
    /// The byte reported from the optional filter object, 0 without one.
    pub filter: u8,
    /// The definition name, zero-terminated within the field.
    pub name: [u8; NAME],
    /// Padding to the native eight-byte alignment.
    pub pad: [u8; 6],
}

x4::plain_struct!(Voice {
    emitter,
    gain,
    att,
    vol,
    var,
    fade,
    pos,
    eff,
    flags,
    state,
    mode,
    dim,
    filter,
    name,
    pad
});

impl Voice {
    /// Empty native voice with unavailable position and gain.
    pub const EMPTY: Self = Self {
        emitter: 0,
        gain: -1.0,
        att: 0.0,
        vol: 0.0,
        var: 0.0,
        fade: 0.0,
        pos: -1.0,
        eff: -1.0,
        flags: 0,
        state: 0,
        mode: 0,
        dim: 0,
        filter: 0,
        name: [0; NAME],
        pad: [0; 6],
    };
}

/// Counts cover all voices the walk sampled, regardless of output capacity.
#[derive(Default)]
pub struct Totals {
    /// Tree nodes visited.
    pub walked: u32,
    /// Voices found playing.
    pub playing: u32,
    /// Voices whose record could not be read.
    pub bad: u32,
    /// Records written to the output.
    pub kept: usize,
}
