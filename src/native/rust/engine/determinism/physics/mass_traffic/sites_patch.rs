//! Validate the four indirect calls, then update just the displacement in an aligned block.
use x4::data::zone;
use x4::patch::OwnPage;
use x4::{Address, image, patch};

use super::x4_needs::Site;
use super::{c_api, x4_needs};

/// Number of separately hashed instruction ranges.
pub const PINS: usize = 7;
/// Storage for the shared and optional function slots.
pub const PAGE_BYTES: usize = 4096;
/// Size of an indirect call through an import slot.
const CALL: u32 = 6;

/// A site can be unmodified, held by this module or changed by someone else.
#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum State {
    /// The import slot in X4's image.
    Original = 0,
    /// A slot on our page.
    Ours = 1,
    /// A failed read or an unrecognized instruction or destination.
    Foreign = -1,
}

/// Signed displacement relative to the end of the call.
pub fn displacement(site: u32, target: Address) -> i32 {
    patch::disp_to(site, CALL, target.as_c())
}

impl Site {
    /// A candidate page must be within reach of the complete call.
    fn reaches(self, page: Address) -> bool {
        patch::disp_fits(self.rva(), CALL, self.slot(page).as_c())
    }

    /// X4's original displacement, calculated on the running image.
    fn original(self) -> i32 {
        displacement(self.rva(), image::address(self.import()))
    }

    /// The displacement to this hook's slot.
    fn redirect(self) -> i32 {
        displacement(self.rva(), self.slot(c_api::PAGE.get()))
    }

    /// Check the complete signature before interpreting the displacement.
    fn current(self) -> Option<i32> {
        match self {
            Self::Traffic | Self::Start => {
                let now = image::address(self.rva()).read::<[u8; 6]>()?;
                if now[..2] != [0xff, 0x15] {
                    return None;
                }
                Some(i32::from_le_bytes(now[2..].try_into().ok()?))
            }
            Self::Quit => {
                let now = image::address(x4_needs::quit_shape()).read::<[u8; 28]>()?;
                if now[..24] != c_api::quit_shape() {
                    return None;
                }
                Some(i32::from_le_bytes(now[24..].try_into().ok()?))
            }
            Self::Pose => x4_needs::pose_displacement(),
        }
    }

    /// Prefer the original import when classifying a displacement.
    pub fn state(self) -> State {
        let Some(current) = self.current() else {
            return State::Foreign;
        };
        if current == self.original() {
            State::Original
        } else if !c_api::PAGE.get().is_null() && current == self.redirect() {
            State::Ours
        } else {
            State::Foreign
        }
    }

    /// Replace the displacement only if it still has the expected value at the instant of the CAS.
    fn swap(self, expected: i32, value: i32) -> bool {
        let field = self.rva() + 2;
        let offset = (field & 15) as usize;
        if offset > 12 {
            return false;
        }
        let block = image::address(field & !15);
        let Some(old) = patch::protect_code(block, 16, patch::PAGE_EXECUTE_READWRITE) else {
            return false;
        };
        let current = block.load_plain::<[u8; 16]>();
        let mut desired = current;
        let range = offset..offset + 4;
        let matches = current[range.clone()] == expected.to_le_bytes();
        desired[range].copy_from_slice(&value.to_le_bytes());
        let ok = matches && patch::cas_block(block, current, desired) == Some(current);
        patch::protect_code(block, 16, old);
        patch::flush_code(block, 16);
        ok
    }

    /// Mark the site only after successfully acquiring it.
    fn install(self) -> bool {
        if !self.swap(self.original(), self.redirect()) {
            return false;
        }
        c_api::mark(self, 1);
        true
    }

    /// A missing or foreign optional call does not prevent the shared hooks from working.
    pub fn optional(self) -> bool {
        if c_api::done(self) {
            return true;
        }
        let page = c_api::PAGE.get();
        if page.is_null() || !self.reaches(page) || self.state() != State::Original {
            return false;
        }
        self.slot(page).store_plain(c_api::hook(self));
        self.install()
    }

    /// Restore only a slot we still own, or acknowledge an already original displacement.
    pub fn remove(self) -> bool {
        if !c_api::done(self) {
            return true;
        }
        match self.state() {
            State::Ours if self.swap(self.redirect(), self.original()) => {}
            State::Original => {}
            _ => return false,
        }
        c_api::mark(self, 0);
        true
    }
}

/// Validate a block after restoring shared call displacements and the camera module's original bytes.
fn pin(index: usize) -> bool {
    let rva = c_api::pin_rva(index);
    let size = c_api::pin_size(index);
    let mut copy = [0; 512];
    let Some(bytes) = copy.get_mut(..size as usize) else {
        return false;
    };
    if !image::address(rva).read_into(bytes) {
        return false;
    }
    for site in Site::REQUIRED {
        let at = site.rva();
        if at < rva || at.wrapping_add(CALL) > rva.wrapping_add(size) {
            continue;
        }
        if site.state() == State::Foreign {
            return false;
        }
        let offset = (at - rva) as usize + 2;
        bytes[offset..offset + 4].copy_from_slice(&site.original().to_le_bytes());
    }
    c_api::original_bytes(rva, bytes) && c_api::hash_ok(index, bytes)
}

/// The first failed prefix refuses this build.
pub fn pins() -> bool {
    (0..PINS).all(pin)
}

/// Search both sides of the traffic call for a page within reach of the required sites.
pub fn allocate() -> Address {
    let anchor = &zone::proposed::site::MOVE_TRAFFIC_TRY_ENTER_CALL;
    OwnPage::<PAGE_BYTES>::near(anchor, |page| {
        Site::REQUIRED.into_iter().all(|site| site.reaches(page.address_at::<0>()))
    })
    .map_or(Address::NULL, |page| page.address_at::<0>())
}

/// Stop on the first failed patch so the caller can roll back earlier sites.
pub fn install_required() -> bool {
    Site::REQUIRED.into_iter().all(Site::install)
}

/// Attempt both restorations even if the first one is foreign.
pub fn remove_required() -> bool {
    let traffic = Site::Traffic.remove();
    let start = Site::Start.remove();
    traffic && start
}
