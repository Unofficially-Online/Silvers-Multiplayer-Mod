//! Read the worker's own thread block and the cache's five work counts.
use x4::data::{nav_mesh_cache as cache, thread, thread_state};
use x4::{Address, image, tls};

use super::c_api as c;

/// Initialize X4's first TLS block on demand, then check the same block again.
pub fn thread_block() -> Address {
    let block = tls::x4_block();
    if block.is_null() {
        return Address::NULL;
    }
    let flag = block.offset(thread_state::INITIALIZED);
    if flag.load_plain::<u8>() == 0 {
        let init = image::address(thread::rva::STATE_INIT).as_c_fn::<extern "C" fn()>();
        init.expect("mesh worker TLS initializer")();
        c::tls_inits.set(c::tls_inits.get().wrapping_add(1));
    }
    if flag.load_plain::<u8>() != 0 { block } else { Address::NULL }
}

/// Read the four priority sets in order, then the rebuild list. Stop at the first unreadable count.
pub fn pending(at: Address) -> Option<i64> {
    if at.is_null() {
        return None;
    }
    let mut total = 0u64;
    for offset in [
        cache::REQUEST_SET0_COUNT,
        cache::REQUEST_SET1_COUNT,
        cache::REQUEST_SET2_COUNT,
        cache::REQUEST_SET3_COUNT,
        cache::REBUILD_LIST_SIZE,
    ] {
        let mut count = 0;
        if c::read_count(at.offset(offset), &mut count) == 0 {
            return None;
        }
        total = total.wrapping_add(count);
    }
    Some(total as i64)
}
