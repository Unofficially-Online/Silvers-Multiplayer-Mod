//! X4's aim config as its player aim reads it (*game_parameters + aim_assist_angle, aim_assist_range): the cone's
//! cosine and the lock's minimum distance (paim_config).
use x4::data::{game_parameters, input_config};
use x4::{Address, image};

use super::c_api;
use super::state::{STATE, count_loud};

/// C's paim_config: each value written where it was read (also on a later failure); true when both are finite.
pub fn config_into(cone: &mut f32, min_distance: &mut f32) -> bool {
    let mut read = || -> bool {
        let Some(config) =
            image::address_in(c_api::pnat_base(), game_parameters::global::INSTANCE.rva).read::<Address>()
        else {
            return false;
        };
        if config.is_null() {
            return false;
        }
        let Some(value) = config.offset(input_config::proposed::AIM_ASSIST_ANGLE).read::<f32>() else {
            return false;
        };
        *cone = value;
        let Some(value) = config.offset(input_config::proposed::AIM_ASSIST_RANGE).read::<f32>() else {
            return false;
        };
        *min_distance = value;
        cone.is_finite() && min_distance.is_finite()
    };
    if !read() {
        count_loud(&STATE.counts.config_unread);
        return false;
    }
    if STATE.quiet.get() == 0 {
        STATE.last_cone.set(*cone);
        STATE.last_min_distance.set(*min_distance);
    }
    true
}

/// The cone's cosine and the lock's minimum distance; None when not readable (paim_config with locals).
pub fn config() -> Option<(f32, f32)> {
    let (mut cone, mut min_distance) = (0.0f32, 0.0f32);
    config_into(&mut cone, &mut min_distance).then_some((cone, min_distance))
}
