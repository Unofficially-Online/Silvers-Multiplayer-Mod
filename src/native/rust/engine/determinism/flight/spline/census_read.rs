//! The census state of a spline model (C's spline_state): its progress and three speed scale factors, when
//! the model is a spline model of `agent` and all four are finite floats.
use x4::data::{flight_control_model, spline_flight_control_model};
use x4::{Address, image};

/// The model's vtable as a spline model holds it: the update entry minus its slot offset.
fn spline_vtable() -> Address {
    let entry = image::address(spline_flight_control_model::site::VTABLE_UPDATE.rva);
    let slot_offset = spline_flight_control_model::proposed::UPDATE_SLOT_OFFSET as usize;
    Address::new(entry.value().wrapping_sub(slot_offset))
}

/// The four words into `values` (written before the finite check, as C's); false when the model is not a
/// spline model of `agent`, a read fails or a word is not a finite float.
pub fn census_state(model: Address, agent: Address, values: &mut [u32]) -> bool {
    if model.read::<Address>() != Some(spline_vtable())
        || model.offset(flight_control_model::proposed::AGENT).read::<Address>() != Some(agent)
        || !model.offset(spline_flight_control_model::PROGRESS).read_slice(values)
    {
        return false;
    }
    values.iter().all(|&word| f32::from_bits(word).is_finite())
}
