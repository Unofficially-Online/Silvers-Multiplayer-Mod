//! The delivery call in ProcessDueEvents and its five fingerprint ranges.
use x4::data::{event_source, event_system};
use x4::{Address, image, mem, pin_ok, thunk};

/// The gate's dispatch to event_order_deliver (EVENT_ORDER_THUNK).
pub const DELIVERY_OFFSET: u32 = 1984;
/// The original word around the call of DeliverEvent, including the neighbouring instruction bytes.
pub const NATIVE_WORD: u64 = 0x8d48_0000_009a_e810;
/// The dispatch jump occupying the delivery thunk's slot.
pub const DELIVERY: thunk::Slot = thunk::Slot::at(DELIVERY_OFFSET);

/// The start of the word containing the call.
pub fn site() -> Address {
    image::address(event_system::site::PROCESS_DUE_EVENTS_DELIVER_WORD.rva)
}

/// The next instruction after the call, on the loaded image.
pub fn continuation() -> Address {
    image::address(event_system::PROCESS_DUE_EVENTS_DELIVER_RETURN)
}

/// Replace only the four-byte displacement in the saved word.
pub fn redirect(at: Address, distance: i32) {
    at.offset(2).store_plain(distance);
}

/// The two delivery-loop ranges, delivery itself, the slot release and the destructor's batch scan.
pub fn pins() -> bool {
    mem::hash_ok_at(
        event_system::function::PROCESS_DUE_EVENTS.address(),
        0x882,
        c"0ca7057e3b157a79c5479532d13ac6d04f9be534b9435f72b7abc281c458e475",
    ) && mem::hash_ok_at(
        continuation().as_c(),
        0x95,
        c"e352aaa4dad9fe5916d82aa7f1849a70aaa78286e6b43e8b5e191ee981530d18",
    ) && mem::hash_ok_at(
        event_source::function::DELIVER_EVENT.address(),
        0x1d3,
        c"b605dc6a10b27c1d26b2ecd6f30d8e7c93641c56162a89c9c995eee83d3447f5",
    ) && mem::hash_ok_at(
        event_system::function::RELEASE_DUE_SLOT.address(),
        0xab,
        c"59552f2255c6310a705813c8826d465b6db645356ed77771f8606a8f8e0a561d",
    ) && pin_ok(&event_source::pin::DESTRUCT_BATCH_SCAN)
}
