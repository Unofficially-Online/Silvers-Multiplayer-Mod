//! Query the already loaded OpenAL library only through the pinned image's import slots and their module.
use x4::data::{open_al, sound_instance, x_sfx};
use x4::{Address, Cell, ffi, image, math, mem, os};

/// OpenAL's AL_GAIN parameter (an OpenAL constant, not X4's).
pub const GAIN: u32 = 0x100a;
/// OpenAL's AL_POSITION parameter (an OpenAL constant, not X4's).
pub const POSITION: u32 = 0x1004;
/// alGetSourcef / alGetSourcefv: source, parameter, out values.
pub type Query = extern "C" fn(u32, u32, *mut f32);
/// alGetError: takes and clears the pending error.
pub type Drain = extern "C" fn() -> u32;

/// The fixture replaces these exact variables through the generated shell.
pub static GET: Cell<Option<Query>> = Cell::new(None);
/// The optional vector query, resolved in the scalar query's module.
pub static VECTOR: Cell<Option<Query>> = Cell::new(None);
/// The error drain from the image's import slot.
pub static ERROR: Cell<Option<Drain>> = Cell::new(None);

/// Both callable slots are required. A failed hash or read leaves all three cached pointers untouched.
pub fn pins(base: Address) -> bool {
    use x_sfx::proposed::{function, pin};
    if base.is_null() {
        return false;
    }
    for entry in [
        pin::APPLY_OCCLUSION,
        function::DISTANCE_ATTENUATION,
        pin::PLACE,
        function::SET_GAIN,
        function::BASE_UPDATE_VOICES,
        sound_instance::proposed::function::VOICE_UPDATE,
    ] {
        let at = image::address_in(base, entry.rva);
        if !mem::hash_ok_c(ffi::slice(at.as_c(), entry.size as usize), entry.sha) {
            return false;
        }
    }
    let Some(get) = image::address_in(base, open_al::global::IMPORT_AL_GET_SOURCEF.rva).read::<Address>()
    else {
        return false;
    };
    let Some(error) = image::address_in(base, open_al::global::IMPORT_AL_GET_ERROR.rva).read::<Address>()
    else {
        return false;
    };
    let (Some(get), Some(error)) = (get.as_c_fn::<Query>(), error.as_c_fn::<Drain>()) else {
        return false;
    };
    GET.set(Some(get));
    ERROR.set(Some(error));
    true
}

/// Resolve alGetSourcefv in the DLL owning alGetSourcef, without loading another copy.
pub fn find_vector(get: Address) -> Option<Query> {
    if get.is_null() {
        return None;
    }
    os::export_of(os::module_of(get)?, c"alGetSourcefv")?.as_c_fn()
}

/// Clear the OpenAL error once after every actual query, including one that left its output unchanged.
fn query(call: Query, source: u32, property: u32, out: &mut [f32]) {
    call(source, property, out.as_mut_ptr());
    if let Some(drain) = ERROR.get() {
        drain();
    }
}

/// The scalar query leaves the unavailable sentinel unchanged when no source is attached.
pub fn gain(source: u32) -> f32 {
    let mut value = [-1.0];
    if source != 0
        && let Some(call) = GET.get()
    {
        query(call, source, GAIN, &mut value);
    }
    value[0]
}

/// Only a positional voice with a finite squared distance has a measured distance.
pub fn distance(source: u32, dim: u8) -> f32 {
    if source != 0
        && dim == 3
        && let Some(call) = VECTOR.get()
    {
        let mut p = [0.0; 3];
        query(call, source, POSITION, &mut p);
        let d2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
        if d2.is_finite() {
            return math::sqrtf(d2);
        }
    }
    -1.0
}
