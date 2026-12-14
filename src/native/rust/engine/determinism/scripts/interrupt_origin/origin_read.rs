//! Which known X4 call a return address is (C: interrupt_origin_read).
use super::c_api;
use super::pins_verify::{call_before, owned};
use super::state::STATE;
use super::types::{Origin, Source};
use x4::Address;

/// The origin of a return address: a verified portable caller, an unknown image call, or outside the image.
pub fn origin_read(address: Address) -> Origin {
    let mut result = Origin { raw: 0, caller: 0, source: Source::OUTSIDE, pad: [0; 4] };
    if !c_api::in_image(address) {
        return result;
    }
    result.raw = x4::image::rva900_of(address) as u64;
    result.source = Source::UNKNOWN_IMAGE_CALL;
    for site in STATE.callsites.get() {
        if result.raw != u64::from(site.caller) {
            continue;
        }
        result.source = Source::UNVERIFIED_SITE;
        if STATE.ready.is_set() && owned() && call_before(site.caller) == Some(site.call) {
            result.caller = u64::from(site.caller);
            result.source = Source::VERIFIED;
        }
        break;
    }
    result
}
