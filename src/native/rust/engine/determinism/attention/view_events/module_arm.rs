//! Arming, once on the UI thread before the first tick: PostEvent, the four call sites and the events'
//! destructor as pinned, then the four calls pointed at the filter (C's vev_arm).
use core::sync::atomic::Ordering;

use x4::data::{event_base, event_source};
use x4::{Address, CText, image, os};

use super::c_api;
use super::state::STATE;
use super::types::*;

/// Record why the arming was refused; always false (C's vev_refuse).
fn arming_refuse(why: CText) -> bool {
    STATE.why.set(why);
    false
}

/// Whether X4's code at the image `base` is the code the module was written for (PostEvent whole, each site's
/// window, each event vtable's slot 0 = the deleting destructor); the refusal's word when not.
fn pins_verify(base: Address) -> Result<(), CText> {
    let post = &event_source::function::POST_EVENT;
    if !c_api::pin_hash_ok(image::address_in(base, post.rva), post.size, CText::of(post.sha())) {
        return Err(CText::of(c"post"));
    }
    let destructor = image::address_in(base, event_base::proposed::function::DELETE.rva).value();
    for kind in 0..KINDS {
        let site = image::address_in(base, c_api::site_rva(kind));
        let window = Address::new(site.value().wrapping_sub(PIN_BEFORE_BYTES as usize));
        if !c_api::pin_hash_ok(window, PIN_BYTES, c_api::site_sha(kind)) {
            return Err(CText::of(c"site"));
        }
        let slot0 = image::address_in(base, c_api::site_vtable(kind)).read::<usize>();
        if slot0 != Some(destructor) {
            return Err(CText::of(c"destructor"));
        }
    }
    Ok(())
}

/// Arm the module (C's vev_arm): true when armed now or already.
pub fn module_arm() -> bool {
    if STATE.installed.is_set() {
        STATE.on.swap(1, Ordering::SeqCst);
        return true;
    }
    if c_api::issued_tick() != 0 || os::thread_id() != c_api::ui_thread() || c_api::native_base().is_null() {
        return false;
    }
    let base = c_api::native_base();
    if let Err(why) = pins_verify(base) {
        return arming_refuse(why);
    }
    if !c_api::slots_page_ready() {
        return arming_refuse(CText::of(c"page"));
    }
    STATE.base.set(base);
    STATE.native_post.set(image::address_in(base, event_source::function::POST_EVENT.rva).as_c_fn());
    STATE
        .native_destructor
        .set(image::address_in(base, event_base::proposed::function::DELETE.rva).as_c_fn());
    for kind in 0..KINDS {
        if c_api::site_install(kind) {
            continue;
        }
        // Take back the calls already ours, last first, as C's while (i--) does.
        for earlier in (0..kind).rev() {
            let _ = c_api::site_uninstall(earlier);
        }
        return arming_refuse(CText::of(c"install"));
    }
    STATE.installed.set(true);
    STATE.why.set(CText::of(c"-"));
    STATE.on.swap(1, Ordering::SeqCst);
    true
}
