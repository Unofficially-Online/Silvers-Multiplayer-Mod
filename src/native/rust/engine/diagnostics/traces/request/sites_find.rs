//! The six request calls of the Steering step, by their return addresses.
use x4::data::steering_flight_control_model::proposed::rva;

/// The return addresses of the six requests: three angular (group 0), then three linear (group 1).
const SITES: [u32; 6] = [
    rva::STEP_REQUEST_RETURN_1,
    rva::STEP_REQUEST_RETURN_2,
    rva::STEP_REQUEST_RETURN_3,
    rva::STEP_REQUEST_RETURN_4,
    rva::STEP_REQUEST_RETURN_5,
    rva::STEP_REQUEST_RETURN_6,
];

/// Requests per group (the three axes).
const AXES: usize = 3;

/// The request a caller is: (group, axis), None for any other caller (request_site).
pub fn site(caller: usize) -> Option<(u32, u32)> {
    let i = SITES.iter().position(|&site| caller == site as usize)?;
    Some(((i / AXES) as u32, (i % AXES) as u32))
}
