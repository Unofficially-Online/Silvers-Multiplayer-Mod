//! The four entry jumps share the slots' near page. The original runs through the whole stolen head.
use core::ffi::c_void;

use x4::data::{menu_handler, player, player_controller, renderer};
use x4::hook::Code;
use x4::patch::{self, CodePage};
use x4::{Address, image};

use super::c_api;

/// The shared near page size, checked against PVIEW_PAGE.
pub const PAGE_BYTES: usize = 4096;

/// C owns each site's pin, original head, patched bytes and installed flag.
pub struct Entry<const N: usize> {
    /// Image offset of the function entry in the reference build.
    pub rva: u32,
    /// Offset of the jump to the wrapper on the shared page.
    pub stub: u32,
    /// Offset of the original instructions and the jump back on that page.
    pub trampoline: u32,
    /// Read the flag that records whether this site owns the jump.
    installed: extern "C" fn() -> i32,
    /// Publish a successful install or restore to the C flag.
    mark: extern "C" fn(i32),
    /// Check the entry bytes for this site before patching.
    pinned: extern "C" fn() -> i32,
    /// Return the complete instructions displaced by the jump.
    head: extern "C" fn() -> *const u8,
    /// Return the C buffer that holds the five jump bytes for restoration.
    patched: extern "C" fn() -> Address,
    /// Return the entry point that receives calls through the stub.
    wrapper: extern "C" fn() -> *mut c_void,
}

impl<const N: usize> Entry<N> {
    /// Read C's complete instructions, even when the patch replaces just five bytes.
    fn original(&self) -> [u8; N] {
        Address::new((self.head)() as usize).load_plain()
    }

    /// The test override takes precedence over the trampoline.
    pub fn target(&self, test: Address) -> Address {
        if test.is_null() { c_api::page().offset(self.trampoline as usize) } else { test }
    }

    /// Write both jumps before publishing the entry. Scan needs the extra events, menu pins cancel last.
    pub fn install(&self) {
        if (self.installed)() != 0 {
            return;
        }
        let Some(page) = CodePage::<PAGE_BYTES>::from_c(c_api::page().as_c()) else {
            return;
        };
        if self.rva == SCAN.rva && c_api::events_more() == 0 {
            return;
        }
        if (self.pinned)() == 0 {
            return;
        }
        let head = self.original();
        if !image::bytes_are_in(c_api::native_base(), self.rva, &head) {
            return;
        }
        let wrapper = Code::from_c((self.wrapper)()).expect("entry wrapper");
        if !page.write(|out| {
            if !out.jump(self.stub, wrapper) {
                return false;
            }
            let resume = image::address_in(c_api::native_base(), self.rva).offset(N);
            out.trampoline(self.trampoline, &head, resume)
        }) {
            return;
        }
        let site = image::address_in(c_api::native_base(), self.rva);
        let stub = c_api::page().offset(self.stub as usize);
        let jump = patch::jump_bytes(patch::rel32(site, stub));
        (self.patched)().store_plain(jump);
        if self.rva == MENU.rva {
            c_api::menu_conv_set(c_api::cancel_pinned());
        }
        if patch::swap_block(c_api::native_base(), self.rva, &head[..5], &jump) {
            (self.mark)(1);
        }
    }

    /// Keep ownership when the compare-and-swap refuses the restore.
    pub fn restore(&self) {
        if (self.installed)() != 0 {
            let jump = (self.patched)().load_plain::<[u8; 5]>();
            if patch::swap_block(c_api::native_base(), self.rva, &jump, &self.original()[..5]) {
                (self.mark)(0);
            }
        }
    }
}

/// Suit and teleport fade on the shared page.
pub const FADE: Entry<9> = Entry {
    rva: renderer::proposed::function::FADE_SCREEN.rva,
    stub: 0x120,
    trampoline: 0x140,
    installed: c_api::fade_installed,
    mark: c_api::fade_mark,
    pinned: c_api::fade_pinned,
    head: c_api::fade_head,
    patched: c_api::fade_patched,
    wrapper: c_api::fade_wrapper,
};

/// Seat menu on the shared page.
pub const MENU: Entry<5> = Entry {
    rva: menu_handler::proposed::function::OPEN_MENU.rva,
    stub: 0x940,
    trampoline: 0x960,
    installed: c_api::menu_installed,
    mark: c_api::menu_mark,
    pinned: c_api::menu_pinned,
    head: c_api::menu_head,
    patched: c_api::menu_patched,
    wrapper: c_api::menu_wrapper,
};

/// Controller frame refresh on the shared page.
pub const ZONE: Entry<5> = Entry {
    rva: player_controller::proposed::function::REFRESH_FRAME.rva,
    stub: 0x1c0,
    trampoline: 0x1e0,
    installed: c_api::zone_installed,
    mark: c_api::zone_mark,
    pinned: c_api::zone_pinned,
    head: c_api::zone_head,
    patched: c_api::zone_patched,
    wrapper: c_api::zone_wrapper,
};

/// Scan progress on the shared page.
pub const SCAN: Entry<6> = Entry {
    rva: player::proposed::function::SCAN_PROGRESS.rva,
    stub: 0x2c0,
    trampoline: 0x2e0,
    installed: c_api::scan_installed,
    mark: c_api::scan_mark,
    pinned: c_api::scan_pinned,
    head: c_api::scan_head,
    patched: c_api::scan_patched,
    wrapper: c_api::scan_wrapper,
};
