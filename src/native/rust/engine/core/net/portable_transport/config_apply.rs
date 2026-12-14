//! Enable the saved portable fixture only before the UI thread issues a step.
use x4::{CText, os};

use super::c_api::{self as c, Agent};

/// The only boot option permitted by the untouched fixture.
const FIXTURE_OPTION: u64 = 1_u64 << 46;

/// Repeating a configuration after arming succeeds only with the same digest and deadline.
pub fn configure(agent: Agent, startup: u32) -> bool {
    if !agent.valid() || startup < c::timeout() || !(1000..=900_000).contains(&startup) {
        return false;
    }
    if c::enabled.get() != 0 {
        return c::active() != 0
            && c::finishing.get() == 0
            && startup == c::startup_ms.get()
            && agent.matches();
    }
    if c::active() == 0
        || c::boot_mode() == 0
        || c::boot_phase() != 0
        || c::issued() != 0
        || c::slot() != 1
        || c::pair() == 0
        || os::thread_id() != c::ui_thread()
        || c::configured() == 0
        || c::failures() != 0
        || c::boot_options() != FIXTURE_OPTION
        || c::empty_commands() == 0
    {
        return false;
    }
    agent.save();
    c::startup_ms.set(startup);
    c::enabled.set(1);
    c::stage(CText::of(c"configured"));
    true
}
