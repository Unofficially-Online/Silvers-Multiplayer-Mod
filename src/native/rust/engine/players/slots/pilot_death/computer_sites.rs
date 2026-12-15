//! Arm the computer before the first tick. The C installers own the near-page stubs and patch bytes.
use x4::c::flag;
use x4::gate;

use super::{bar_sites, c_api, computer_pins};

/// Autopilot posts are required. Player updates and the bar have their own optional pins.
pub fn arm() -> bool {
    if c_api::computer_on() != 0 {
        return true;
    }
    if c_api::forward_on() == 0
        || !gate::active()
        || c_api::issued() != 0
        || !gate::on_frame_thread()
        || !computer_pins::pins()
        || c_api::engaged_original() == 0
    {
        return false;
    }
    c_api::player_pins_set(flag(computer_pins::player_pins() && c_api::hazard_original() != 0));
    let bar = bar_sites::pins() && c_api::show_original() != 0 && c_api::hide_original() != 0;
    c_api::bar_pins_set(flag(bar));
    c_api::bar_reset();
    c_api::computer_reset();
    c_api::computer_enable();
    true
}

/// Install the atmosphere and hazard posts together, then try the click independently.
pub fn install_player() {
    if c_api::player_pins_ok() == 0
        || c_api::hazard_installed() != 0
        || c_api::atmosphere_installed() != 0
        || c_api::page().is_null()
        || c_api::atmosphere_install() == 0
    {
        return;
    }
    c_api::atmosphere_installed_set(1);
    if c_api::hazard_install() == 0 {
        if c_api::atmosphere_restore() != 0 {
            c_api::atmosphere_installed_set(0);
        }
        return;
    }
    c_api::hazard_copy();
    c_api::hazard_ours(1);
    c_api::hazard_installed_set(1);
    c_api::click_original();
    if c_api::click_install() != 0 {
        c_api::click_copy();
        c_api::click_ours(1);
        c_api::click_installed_set(1);
    }
}

/// Publish the pair of autopilot posts before the player update and bar sites.
pub fn install() {
    if c_api::computer_installed() != 0 || c_api::computer_on() == 0 || c_api::page().is_null() {
        return;
    }
    if c_api::disengaged_install() == 0 {
        return;
    }
    if c_api::engaged_install() == 0 {
        c_api::disengaged_restore();
        return;
    }
    c_api::computer_installed_set(1);
    install_player();
    c_api::bar_install();
}

/// Compare each installed site against its saved patch in pilot native's image.
pub fn intact() -> bool {
    c_api::computer_installed() == 0
        || (c_api::engaged_intact() != 0
            && c_api::disengaged_intact() != 0
            && (c_api::hazard_installed() == 0 || c_api::hazard_intact() != 0)
            && (c_api::atmosphere_installed() == 0 || c_api::atmosphere_intact() != 0)
            && (c_api::click_installed() == 0 || c_api::click_intact() != 0)
            && c_api::bar_intact() != 0)
}

/// Stop taking notes first. Attempt every restore, keeping failed sites visible to the tick check.
pub fn restore() {
    if c_api::computer_installed() == 0 {
        return;
    }
    c_api::computer_installed_set(0);
    let mut restored = c_api::engaged_restore() != 0;
    restored &= c_api::disengaged_restore() != 0;
    if c_api::hazard_installed() != 0 {
        if c_api::hazard_restore() != 0 {
            c_api::hazard_installed_set(0);
            c_api::hazard_ours(0);
        } else {
            restored = false;
        }
    }
    if c_api::atmosphere_installed() != 0 {
        if c_api::atmosphere_restore() != 0 {
            c_api::atmosphere_installed_set(0);
        } else {
            restored = false;
        }
    }
    if c_api::click_installed() != 0 {
        if c_api::click_restore() != 0 {
            c_api::click_installed_set(0);
            c_api::click_ours(0);
        } else {
            restored = false;
        }
    }
    restored &= c_api::bar_restore() != 0;
    if !restored {
        c_api::computer_installed_set(1);
    }
}
