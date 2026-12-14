//! C's page pointer and Windows adapters for the thunk page checks.
use core::ffi::{c_int, c_uint, c_void};

use ::x4::Address;
use ::x4::c::{flag, refer_slice};

use super::page_check::{self, COMMITTED, EXECUTE_READ, MAX_SLOT_BYTES, PAGE_BYTES, PageInfo};

/// The page the gate currently owns.
pub fn page() -> Address {
    page_c()
}

/// Request the fields of the Windows memory record only after the null check.
pub fn query(page: Address) -> Option<PageInfo> {
    let mut info = PageInfo::default();
    (query_c(page, &mut info) != 0).then_some(info)
}

/// The process read must succeed and copy the entire requested range.
pub fn read_slot(offset: u32, actual: &mut [u8]) -> bool {
    let mut copied = 0;
    copy_c(offset, actual.as_mut_ptr(), actual.len(), &mut copied) != 0 && copied == actual.len()
}

/// A null expected buffer refuses without querying the page.
fn bytes_match(offset: u32, expected: *const c_void, size: usize) -> bool {
    !expected.is_null()
        && page_check::matches(offset, size, |actual| actual == refer_slice(expected.cast::<u8>(), size))
}

::x4::c_api! {
    module "x4/thunk_page" prefix x4thpage;
    functions {
        fn thunk_page_rx(page: *const u8) -> c_int = flag(page_check::page_rx(Address::new(page as usize)));
        fn thunk_bytes_match(offset: c_uint, expected: *const c_void, size: usize) -> c_int =
            flag(bytes_match(offset, expected, size));
    }
    imports {
        fn page_c() -> Address = "thunk";
        fn query_c(page: Address, out: *mut PageInfo) -> c_int = "thunk_query_page(page, out)";
        fn copy_c(offset: c_uint, out: *mut u8, size: usize, copied: *mut usize) -> c_int =
            "thunk_copy_slot(offset, out, size, copied)";
    }
    constants {
        THUNK_PAGE_SIZE = PAGE_BYTES;
        THUNK_MAX_SLOT_SIZE = MAX_SLOT_BYTES;
        MEM_COMMIT = COMMITTED;
        PAGE_EXECUTE_READ = EXECUTE_READ;
    }
    layouts {
        type thunk_page_info = PageInfo {
            state: state, protect: protect, allocation: allocation, base: base, size: size,
        };
    }
    c_includes {
        "x4/thunk_page/b5.h";
    }
}
