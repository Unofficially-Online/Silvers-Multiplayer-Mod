//! The radar worker, its loop frame, the sector list and the code fingerprints used at arming.
use x4::data::{gravidar, r#macro, teb, thread, x_lib};
use x4::sync::X4Lock;
use x4::{Address, image, mem, pin_ok};

/// Distance below the saved return address to the cursor in Run's frame.
pub const CURSOR_OFFSET: usize = gravidar::proposed::RUN_CURSOR_FRAME_OFFSET;

/// The live worker, only while it still has the expected vtable.
pub fn worker() -> Option<Address> {
    let at = image::address(gravidar::global::INSTANCE.rva).load_plain::<Address>();
    if at.is_null() || at.read::<Address>()? != image::address(gravidar::global::VTABLE.rva) {
        return None;
    }
    Some(at)
}

/// Run returns here in the thread entry trampoline.
pub fn return_address() -> u64 {
    image::address(x_lib::proposed::THREAD_ENTRY_TRAMPOLINE_RUN_RETURN).value() as u64
}

/// Read the two bounds separately, base first, as in the Windows path.
pub fn stack_bounds(thread: Address) -> Option<(usize, usize)> {
    if thread.is_null() {
        return None;
    }
    let base = thread.offset(teb::proposed::STACK_BASE).read::<usize>()?;
    let limit = thread.offset(teb::proposed::STACK_LIMIT as usize).read::<usize>()?;
    (base > limit && (base | limit) & 7 == 0).then_some((base, limit))
}

/// The worker's ready lock protects the cursor and ready byte.
pub fn ready_lock(worker: Address) -> X4Lock {
    X4Lock::at(worker.offset(gravidar::READY_LOCK))
}

/// The list lock protects priority and the sector slots.
pub fn list_lock(worker: Address) -> X4Lock {
    X4Lock::at(worker.offset(gravidar::SECTOR_LIST_LOCK))
}

/// The seven ranges must all agree before publishing the mask.
pub fn pins() -> bool {
    mem::hash_ok_at(
        gravidar::function::RUN.address(),
        4688,
        c"d7c4d4cafbec8c8de0fd0cf68f2331452aadb35870f1817a57b05bd59421c29c",
    ) && mem::hash_ok_at(
        gravidar::function::PUBLISH_RESULTS.address(),
        317,
        c"89362a2325ff0149e2e41e08628ad92eb2405e592c3dfc6f3e3e148667399daa",
    ) && pin_ok(&gravidar::proposed::pin::INIT_SECTOR_INSERT_CODE)
        && pin_ok(&r#macro::proposed::pin::GET_NAME)
        && pin_ok(&thread::proposed::function::ENTRY_TRAMPOLINE)
        && mem::hash_ok_at(
            gravidar::function::SCAN_SECTOR.address(),
            96,
            c"061fd637db836b4c611e1a3d5c91c4994d739cdcdf4076864a09585341b3754a",
        )
        && pin_ok(&gravidar::proposed::pin::INIT_ENABLE_KICK_CODE)
}
