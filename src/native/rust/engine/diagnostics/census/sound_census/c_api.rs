//! One set of OpenAL function slots, shared with the native fixture and the UI sampler.
use x4::c::{Opaque, c_char, c_int, c_uint, flag};
use x4::data::{open_al, sound_instance, sound_manager, x_sfx};
use x4::{Address, Row, ffi};

use super::types::{CLASSES, LIMIT, NAME, POINTS, Totals, Voice, WALK_LIMIT};
use super::{levels, open_al as al, output, sample, tree};

/// A native test can provide a null curve when the count selects the fallback.
fn native_curve(points: *const f32, count: u32, range: f32, metres: f32) -> f32 {
    let n = if count == 4 { 8 } else { 0 };
    levels::curve(ffi::slice(points, n), range, metres)
}

x4::c_api! {
    module "diagnostics/census/sound_census" prefix x4scen;
    state {
        scen_al_getf: Option<extern "C" fn(c_uint, c_uint, *mut f32)> = al::GET;
        scen_al_getfv: Option<extern "C" fn(c_uint, c_uint, *mut f32)> = al::VECTOR;
        scen_al_error: Option<extern "C" fn() -> c_uint> = al::ERROR;
    }
    functions {
        fn scen_pins_ok(base: *const u8) -> c_int = flag(al::pins(Address::new(base as usize)));
        fn scen_find_getfv(getf: Opaque) -> Option<extern "C" fn(c_uint, c_uint, *mut f32)> =
            al::find_vector(Address::new(getf.value()));
        fn scen_curve(points: *const f32, count: c_uint, range: f32, metres: f32) -> f32 =
            native_curve(points, count, range, metres);
        fn scen_walk(
            manager: *mut u8,
            vtable: *const u8,
            out: *mut Voice,
            cap: c_uint,
            walked: *mut c_uint,
            playing: *mut c_uint,
            bad: *mut c_uint
        ) -> c_uint = {
            let voices = ffi::slice_mut(out, (cap as usize).min(LIMIT));
            let result = tree::walk(Address::new(manager as usize), Address::new(vtable as usize), voices);
            ffi::put(walked, result.walked);
            ffi::put(playing, result.playing);
            ffi::put(bad, result.bad);
            result.kept as c_uint
        };
        fn scen_format(
            v: *const Voice,
            kept: c_uint,
            walked: c_uint,
            playing: c_uint,
            bad: c_uint,
            counts: *const u32,
            cls: *const f32,
            out: *mut c_char,
            capacity: usize
        ) -> c_int = {
            let totals = Totals { walked, playing, bad, kept: kept as usize };
            let voices = ffi::slice(v, totals.kept);
            let counts = ffi::slice(counts, 2);
            let classes = ffi::slice(cls, CLASSES);
            if counts.len() == 2 && classes.len() == CLASSES {
                output::format(&mut Row::begin_c(out, capacity), &totals, counts, classes, voices)
            } else {
                0
            }
        };
    }
    lua {
        lua_sound_census = sample::sound_census;
    }
    constants {
        SCEN_MANAGER = sound_manager::global::INSTANCE.rva;
        SCEN_TREE = sound_manager::proposed::VOICE_TREE;
        SCEN_COUNTS = sound_manager::proposed::PLAYING_COUNTS;
        SCEN_VOICE_VTABLE = sound_instance::global::VTABLE.rva;
        SCEN_CLASS_A = x_sfx::global::SOUND_CLASS_VOLUMES_A.rva;
        SCEN_CLASS_B = x_sfx::global::SOUND_CLASS_VOLUMES_B.rva;
        SCEN_CLASS_C = x_sfx::global::SOUND_CLASS_VOLUMES_C.rva;
        SCEN_IAT_GETSOURCEF = open_al::global::IMPORT_AL_GET_SOURCEF.rva;
        SCEN_IAT_GETERROR = open_al::global::IMPORT_AL_GET_ERROR.rva;
        SCEN_AL_GAIN = al::GAIN;
        SCEN_AL_POSITION = al::POSITION;
        SCEN_CURVE_MAX = POINTS;
        SCEN_MAX = LIMIT;
        SCEN_WALK_MAX = WALK_LIMIT;
        SCEN_NAME = NAME;
    }
    layouts {
        type scen_voice = Voice {
            emitter: emitter, gain: gain, att: att, vol: vol, var: var, fade: fade,
            pos: pos, eff: eff, flags: flags, state: state, mode: mode, dim: dim, filter: filter, name: name
        };
    }
}
