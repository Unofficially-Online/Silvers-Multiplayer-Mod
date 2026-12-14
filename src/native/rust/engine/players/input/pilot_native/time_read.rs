//! This thread's game time from X4's per-thread block (pnat_fn.time in production; cutscene_ready, nav_mesh's
//! join and cover_slots' readers ask it too).
use x4::data::thread_state;
use x4::tls;

/// The game time in this thread's X4 block by plain loads; None when the thread has no block or it is not
/// initialised yet (pnat_time_tls before its finiteness test).
pub fn game_time() -> Option<f64> {
    let block = tls::x4_block();
    if block.is_null() || block.offset(thread_state::INITIALIZED).load_plain::<u8>() == 0 {
        return None;
    }
    Some(block.offset(thread_state::GAME_TIME).load_plain::<f64>())
}
