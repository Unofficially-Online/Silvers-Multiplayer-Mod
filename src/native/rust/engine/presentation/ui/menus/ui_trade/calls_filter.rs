//! What X4 reaches through a hooked export's entry: this client's UI in a local phase becomes one event (the call
//! does not run here; its effect arrives with the apply, on every client); anything else (simulation, the probe,
//! an apply) goes on to X4's own function through the trampoline. The 17 wrappers X4 calls.
use x4::Ordering;

use super::c_api;
use super::events_encode::encode_call;
use super::state::STATE;
use super::types::{ARGS, EVENT_MAX, OP_FFI};

/// A hooked call now is this client's UI, in a local phase, not the probe's own frame (uitrade_capture_now).
pub fn capture_now() -> bool {
    c_api::capture_now() != 0 && c_api::probe_frame() == 0
}

/// Export `hook` takes a float (its spec has an f) (uitrade_has_float).
pub fn has_float(hook: u32) -> bool {
    c_api::spec(hook).contains(&b'f')
}

/// X4's own function of export `hook` through its trampoline (uitrade_forward).
pub fn forward(hook: u32, arguments: &[u64; ARGS], float: f32) -> u64 {
    if has_float(hook) {
        c_api::call_trampoline_float(hook, arguments[0], float);
        return 0;
    }
    c_api::call_trampoline(hook, arguments)
}

/// A hooked export was called (uitrade_hooked). Not this client's UI: X4's own. Else one event; every export is
/// void, so the answer is 0.
pub fn hooked(hook: u32, arguments: &[u64; ARGS], float: f32) -> u64 {
    let counters = &STATE.counters;
    if !capture_now() {
        counters.passed.fetch_add(1, Ordering::SeqCst);
        return forward(hook, arguments, float);
    }
    let mut data = [0u8; EVENT_MAX];
    match encode_call(hook, arguments, float, &mut data) {
        Err(why) => {
            counters.refused.fetch_add(1, Ordering::SeqCst);
            c_api::note_refusal(hook, why);
        }
        Ok(n) => {
            if c_api::push(OP_FFI, &data[..n]) {
                counters.captured.fetch_add(1, Ordering::SeqCst);
            }
        }
    }
    0
}

/// Declares one wrapper per integer export: the entry's jump brings the export's index (UITRADE_W).
macro_rules! wrapper {
    ($name:ident, $hook:expr, $doc:literal) => {
        #[doc = $doc]
        pub extern "C" fn $name(a: u64, b: u64, c: u64, d: u64, e: u64) -> u64 {
            hooked($hook, &[a, b, c, d, e], 0.0)
        }
    };
}

/// Declares one wrapper per export with a float second argument (UITRADE_WF).
macro_rules! wrapper_float {
    ($name:ident, $hook:expr, $doc:literal) => {
        #[doc = $doc]
        pub extern "C" fn $name(a: u64, f: f32) {
            hooked($hook, &[a, 0, 0, 0, 0], f);
        }
    };
}

wrapper!(trade_rule, 0, "X4 calls SetContainerTradeRule here.");
wrapper!(buyable, 1, "X4 calls SetContainerWareIsBuyable here.");
wrapper!(sellable, 2, "X4 calls SetContainerWareIsSellable here.");
wrapper!(buy_limit, 3, "X4 calls SetContainerBuyLimitOverride here.");
wrapper!(sell_limit, 4, "X4 calls SetContainerSellLimitOverride here.");
wrapper!(clear_buy_limit, 5, "X4 calls ClearContainerBuyLimitOverride here.");
wrapper!(clear_sell_limit, 6, "X4 calls ClearContainerSellLimitOverride here.");
wrapper!(add_ware, 7, "X4 calls AddTradeWare here.");
wrapper!(remove_ware, 8, "X4 calls RemoveTradeWare here.");
wrapper_float!(price_factor, 9, "X4 calls SetContainerGlobalPriceFactor here.");
wrapper_float!(build_price_factor, 10, "X4 calls SetContainerBuildPriceFactor here.");
wrapper!(build_method, 11, "X4 calls SetContainerBuildMethod here.");
wrapper!(workforce, 12, "X4 calls SetContainerWorkforceFillCapacity here.");
wrapper!(supply_manual, 13, "X4 calls SetSupplyManual here.");
wrapper!(loop_reserve, 14, "X4 calls SetShipTradeLoopCargoReservationOverride here.");
wrapper!(loop_reserve_clear, 15, "X4 calls RemoveShipTradeLoopCargoReservationOverride here.");
wrapper!(production_offers, 16, "X4 calls UpdateProductionTradeOffers here.");
