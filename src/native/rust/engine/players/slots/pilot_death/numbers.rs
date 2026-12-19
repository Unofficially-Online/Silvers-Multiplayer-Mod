//! X4's numbers and the near page's stub offsets that C neighbours and tests read by their C names: the
//! `constants` entries in c_api.rs give each name to the generated shell as a #define (#[c_define]); the
//! numbers X4's facts already name are read from the x4 crate there instead.

use core::ffi::CStr;

// ---- types ----

/// Stop reason.
pub(super) const PDEATH_STOP_REASON: u32 = 163;

/// On the slots' near page, after the presentation's.
pub(super) const PDEATH_STUB: u32 = 0x80;

/// Player killed slot.
pub(super) const PDEATH_PLAYER_KILLED_SLOT: u32 = 9;

// ---- c_kept_airlock ----

/// Home range.
pub(super) const PVEHK_HOME_RANGE: f64 = 1000.0;

// ---- c_kept_autopilot_bar ----

/// Bar show fn size.
pub(super) const PVEHK_BAR_SHOW_FN_SIZE: u32 = 0x175;

/// Bar hide fn size.
pub(super) const PVEHK_BAR_HIDE_FN_SIZE: u32 = 0x181;

/// X4's call (ff 90 disp32) from the site.
pub(super) const PVEHK_BAR_CALL: u32 = 0xb;

/// On the slots' near page.
pub(super) const PVEHK_BAR_SHOW_STUB: u32 = 0xea0;

/// Bar hide stub.
pub(super) const PVEHK_BAR_HIDE_STUB: u32 = 0xec0;

/// On the slots' near page.
pub(super) const PVEHK_HOLD_RELEASE_STUB: u32 = 0xcc0;

/// Hold take stub.
pub(super) const PVEHK_HOLD_TAKE_STUB: u32 = 0xce0;

// ---- c_kept_computer ----

/// "entering_hazardous_region" (its lea at 0x711ded)
pub(super) const PVEHK_COMPUTER_HAZARD_NAME: u32 = 0x2b4a9f0;

/// Computer atmosphere pin size.
pub(super) const PVEHK_COMPUTER_ATMOSPHERE_PIN_SIZE: u32 = 0x94;

/// "entering_atmosphere" (its lea at 0x711b63)
pub(super) const PVEHK_COMPUTER_ATMOSPHERE_NAME: u32 = 0x2b4aa10;

/// Computer hazard stub.
pub(super) const PVEHK_COMPUTER_HAZARD_STUB: u32 = 0xb00;

/// ...and the 0x20 after it.
pub(super) const PVEHK_COMPUTER_ATMOSPHERE_STUB: u32 = 0xbc0;

/// Hazard sound size.
pub(super) const PVEHK_HAZARD_SOUND_SIZE: u32 = 0x9a;

/// On the slots' near page, after the atmosphere's.
pub(super) const PVEHK_HAZARD_CLICK_STUB: u32 = 0xbe0;

/// Computer engaged pin size.
pub(super) const PVEHK_COMPUTER_ENGAGED_PIN_SIZE: u32 = 0x171;

/// Computer disengaged pin size.
pub(super) const PVEHK_COMPUTER_DISENGAGED_PIN_SIZE: u32 = 0x190;

/// Computer engaged stub.
pub(super) const PVEHK_COMPUTER_ENGAGED_STUB: u32 = 0xdc0;

/// Computer disengaged stub.
pub(super) const PVEHK_COMPUTER_DISENGAGED_STUB: u32 = 0xe80;

// ---- c_kept_deliver_seat ----

/// Due pin.
pub(super) const PVEHK_DUE_PIN: u32 = 0x99bcdf;

/// Due pin size.
pub(super) const PVEHK_DUE_PIN_SIZE: u32 = 0x70;

/// On the slots' near page, after the area jobs' (0x4a0, 0x4c0)
pub(super) const PVEHK_DUE_STUB: u32 = 0x500;

// ---- c_kept_entry_hooks ----

/// Fade size.
pub(super) const PVEHK_FADE_SIZE: u32 = 0x170;

/// Cancel size.
pub(super) const CONV_CANCEL_SIZE: u32 = 0x39;

/// Menu size.
pub(super) const PVEHK_MENU_SIZE: u32 = 0x25b;

/// Zone size.
pub(super) const PVEHK_ZONE_SIZE: u32 = 0x150;

// ---- c_kept_kinds ----

/// Now stub.
pub(super) const PVEHK_NOW_STUB: u32 = 0x560;

/// Objcond check size.
pub(super) const PVEHK_OBJCOND_CHECK_SIZE: u32 = 0xe7;

// ---- c_kept_md_events ----

/// 0x553660: both events built and posted.
pub(super) const PVEHK_EVENT_BUILD: u32 = 0x55411d;

/// Event build size.
pub(super) const PVEHK_EVENT_BUILD_SIZE: u32 = 0x11c;

// ---- c_kept_notices ----

/// Kill ask size.
pub(super) const PVEHK_KILL_ASK_SIZE: u32 = 0x100;

/// Repaired ctor size.
pub(super) const PVEHK_REPAIRED_CTOR_SIZE: u32 = 0x40;

// ---- c_kept_pins_cause ----

/// The eject's ware filter "tagged equipment" (suit_kit.h)
pub(super) const PSUIT_FILTER_VTABLE: u32 = 0x2b9f320;

// ---- c_kept_place ----

/// Place pin size.
pub(super) const PVEHK_PLACE_PIN_SIZE: u32 = 0x5f4;

/// Place stub.
pub(super) const PVEHK_PLACE_STUB: u32 = 0xee0;

// ---- c_kept_scan ----

/// Scan size.
pub(super) const PVEHK_SCAN_SIZE: u32 = 0x70;

/// Scan body.
pub(super) const PVEHK_SCAN_BODY: u32 = 0x71cf80;

/// Scan body size.
pub(super) const PVEHK_SCAN_BODY_SIZE: u32 = 0x20b5;

/// On the slots' near page, after the speech queue's (0x420, 0x440)
pub(super) const PVEHK_SCAN_POST_STUB: u32 = 0x460;

/// The scan body's call of the projection onto this PC's screen (its camera, the out pair, the leak): a 5-byte
/// `call rel32` that crosses a 16-byte block; inside the pinned body.
pub(super) const PVEHK_SCAN_VIEW_SITE: u32 = 0x71d6ae;

/// The function that call reaches: a point's position on the screen through a camera (x, y from the centre).
pub(super) const PVEHK_SCAN_VIEW_PROJECT: u32 = 0x97ba70;

/// On the slots' near page, after the scan posts' (0x460) and before the area jobs' (0x4a0).
pub(super) const PVEHK_SCAN_VIEW_STUB: u32 = 0x480;

// ---- c_kept_shared_listeners ----

/// Fwd listens size.
pub(super) const PVEHK_FWD_LISTENS_SIZE: u32 = 0x99;

// ---- c_kept_suit_entry ----

/// Enter size.
pub(super) const PVEHK_ENTER_SIZE: u32 = 0xf7;

/// On the slots' near page, after the lookup's (0xe0)
pub(super) const PVEHK_ENTER_STUB: u32 = 0x100;

/// Connection find size.
pub(super) const PVEHK_CONNECTION_FIND_SIZE: u32 = 295;

/// Docked size.
pub(super) const PVEHK_DOCKED_SIZE: u32 = 0x6d;

/// Arrived size.
pub(super) const PVEHK_ARRIVED_SIZE: u32 = 0x84;

/// Dock step head.
pub(super) const PVEHK_DOCK_STEP_HEAD: u32 = 0x75;

/// Dock gate size.
pub(super) const PVEHK_DOCK_GATE_SIZE: u32 = 0x86;

// ---- c_kept_suit_kit_launch ----

/// Weapons primary.
pub(super) const PVEHK_WEAPONS_PRIMARY: u32 = 0x6a58;

/// Weapons secondary.
pub(super) const PVEHK_WEAPONS_SECONDARY: u32 = 0x6a70;

/// Active primary.
pub(super) const PVEHK_ACTIVE_PRIMARY: u32 = 0x6a88;

/// Active secondary.
pub(super) const PVEHK_ACTIVE_SECONDARY: u32 = 0x6a8c;

/// Description vtable.
pub(super) const PVEHK_DESCRIPTION_VTABLE: u32 = 0x2ac18a0;

/// Positional slot 829 (+0x19e8): (object, controller, 1, 0)
pub(super) const PVEHK_SET_MOVEMENT: u32 = 829;

/// ...where the setter keeps it (0x745fd9)
pub(super) const PVEHK_MOVEMENT: u32 = 0x200;

/// Player: its inventory, a ware map.
pub(super) const PSUIT_INVENTORY: u32 = 0x398;

/// Component: its macro (a player's: its character)
pub(super) const PSUIT_CHARACTER: u32 = 0x60;

/// Player: the bomb ware chosen last.
pub(super) const PSUIT_BOMB_CHOSEN: u32 = 0x6a38;

/// A component macro's properties: its ware.
pub(super) const PSUIT_MACRO_WARE: u32 = 0x1c8;

/// ...in the holder an empty connection reads.
pub(super) const PSUIT_EMPTY_MACRO: u32 = 0x6f0;

/// Component: its children (+8: the list the walk takes)
pub(super) const PSUIT_COMPONENTS: u32 = 0xa8;

/// U::Ware: its id (std::string)
pub(super) const PSUIT_WARE_ID: u32 = 0x10;

/// U::Macro: its name (std::string)
pub(super) const PSUIT_MACRO_ID: u32 = 0x20;

/// Component vtable +0x11e0: IsClass(class)
pub(super) const PSUIT_IS_CLASS: u32 = 572;

/// Filter test.
pub(super) const PSUIT_FILTER_TEST: u32 = 0x8ee5b0;

// ---- pin digests (C reads them by name: the `strings` entries in c_api.rs) ----

/// The digest C's c_kept_autopilot_bar.h checks under the name PVEHK_BAR_SHOW_FN_SHA.
pub(super) const PVEHK_BAR_SHOW_FN_SHA: &CStr =
    c"48784e562f75db370e27850022b5a8fb6cd21d724203859f8b408ebcbe60c720";

/// The digest C's c_kept_autopilot_bar.h checks under the name PVEHK_BAR_HIDE_FN_SHA.
pub(super) const PVEHK_BAR_HIDE_FN_SHA: &CStr =
    c"384cdc709c6133db87332d426748b07d21b85c655d2c36aa33f415cf25cc286d";

/// The digest C's c_kept_computer.h checks under the name PVEHK_COMPUTER_ATMOSPHERE_SHA.
pub(super) const PVEHK_COMPUTER_ATMOSPHERE_SHA: &CStr =
    c"95f5ba39f7188e21d174782baa19b1451270fcd3f4d2238011cde5d9e6a96092";

/// The digest C's c_kept_computer.h checks under the name PVEHK_HAZARD_SOUND_SHA.
pub(super) const PVEHK_HAZARD_SOUND_SHA: &CStr =
    c"c6341a89f5403d65aaacf6aa1cf3f56a5f7b77c4328eef78a0b4f826722565bb";

/// The digest C's c_kept_computer.h checks under the name PVEHK_COMPUTER_ENGAGED_SHA.
pub(super) const PVEHK_COMPUTER_ENGAGED_SHA: &CStr =
    c"b80da66133fb3a0946916ecba2d8541ba67b340aa2eb7f42c1fef77464652302";

/// The digest C's c_kept_computer.h checks under the name PVEHK_COMPUTER_DISENGAGED_SHA.
pub(super) const PVEHK_COMPUTER_DISENGAGED_SHA: &CStr =
    c"fdfffadae05bce9a6e09eef0b206bb169860c7c96df7f2b50216d791807c6ec2";

/// The digest C's c_kept_deliver_seat.h checks under the name PVEHK_DUE_PIN_SHA.
pub(super) const PVEHK_DUE_PIN_SHA: &CStr =
    c"845bcac9e15b207c9195c5ed42ddcdedc028d0649d0d18d3ebd2bb8711b66851";

/// The digest C's c_kept_entry_hooks.h checks under the name PVEHK_FADE_SHA.
pub(super) const PVEHK_FADE_SHA: &CStr = c"bec27a340681d75915721d0c085fe3975db8516c4ffed84796f9ee9b5bd5125a";

/// The digest C's c_kept_entry_hooks.h checks under the name CONV_CANCEL_SHA.
pub(super) const CONV_CANCEL_SHA: &CStr = c"6d038913cf8196f7f29a81d9d48b47383522540c37cf4f13a60a692525a36e62";

/// The digest C's c_kept_entry_hooks.h checks under the name PVEHK_MENU_SHA.
pub(super) const PVEHK_MENU_SHA: &CStr = c"7e901a2b3eebe35935bc5f456df7841eb55647ac1656b89ccc70f6a5601610f5";

/// The digest C's c_kept_entry_hooks.h checks under the name PVEHK_ZONE_SHA.
pub(super) const PVEHK_ZONE_SHA: &CStr = c"fd0f07686216a79b10edba28734546d7b2d301793798b5003884996c96965679";

/// The digest C's c_kept_kinds.h checks under the name PVEHK_NOW_PIN_SHA.
pub(super) const PVEHK_NOW_PIN_SHA: &CStr =
    c"5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d";

/// The digest C's c_kept_kinds.h checks under the name PVEHK_OBJCOND_CHECK_SHA.
pub(super) const PVEHK_OBJCOND_CHECK_SHA: &CStr =
    c"203f0930653cce3ce623b786b99447545954ad2469009318f4ed4826081c7ab2";

/// The digest C's c_kept_md_events.h checks under the name PVEHK_EVENT_POST_NOW_SHA.
pub(super) const PVEHK_EVENT_POST_NOW_SHA: &CStr =
    c"5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d";

/// The digest C's c_kept_md_events.h checks under the name PVEHK_EVENT_BUILD_SHA.
pub(super) const PVEHK_EVENT_BUILD_SHA: &CStr =
    c"65487259c1e9d0a804b3ac7d3bac2c09ab3c8f838dcb07c1bc5c33ba76335322";

/// The digest C's c_kept_md_events.h checks under the name PVEHK_EVENT_POST_SHA.
pub(super) const PVEHK_EVENT_POST_SHA: &CStr =
    c"58b80a15cd07746aeb8e15c6b91230adeb30b3355fe80f58dc1b93b5c72925c3";

/// The digest C's c_kept_notices.h checks under the name PVEHK_KILL_ASK_SHA.
pub(super) const PVEHK_KILL_ASK_SHA: &CStr =
    c"8658e6b8562c4baea792f82004644aa7434e561df2f80333ffa1d611705c38ed";

/// The digest C's c_kept_notices.h checks under the name PVEHK_REPAIRED_CTOR_SHA.
pub(super) const PVEHK_REPAIRED_CTOR_SHA: &CStr =
    c"eff31ea1abc2056f615b0a8cd5857451db5fde1254bce8359d9deca8db216734";

/// The digest C's c_kept_place.h checks under the name PVEHK_PLACE_PIN_SHA.
pub(super) const PVEHK_PLACE_PIN_SHA: &CStr =
    c"12f3cd069729aa08788d49b7cb1eef39e5e05c4e8f5dbeb88b01c8fc7ddb8842";

/// The digest C's c_kept_scan.h checks under the name PVEHK_SCAN_SHA.
pub(super) const PVEHK_SCAN_SHA: &CStr = c"da24aed61fc050968cfa30091a8b21a5ed05adc14eda67d29d518b11757781b7";

/// The digest C's c_kept_scan.h checks under the name PVEHK_SCAN_BODY_SHA.
pub(super) const PVEHK_SCAN_BODY_SHA: &CStr =
    c"d562229b9cc2af6e4a8cae53299d4ef74c0dabd865c24e878a78657c13d77b53";

/// The digest C's c_kept_shared_listeners.h checks under the name PVEHK_FWD_LOOKUP_SHA.
pub(super) const PVEHK_FWD_LOOKUP_SHA: &CStr =
    c"084258cbc58aec67bc26725e55bf8b8af8e2a3294900f6dda6cda4df102e6954";

/// The digest C's c_kept_shared_listeners.h checks under the name PVEHK_FWD_LISTENS_SHA.
pub(super) const PVEHK_FWD_LISTENS_SHA: &CStr =
    c"a812d3d260bae97bf2547e3e90698adbe20ab0c4f4e486957f45d7708ee03028";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_ENTER_SHA.
pub(super) const PVEHK_ENTER_SHA: &CStr = c"09b162991c875b59a604b1f4265d485a37d4eb8783ee1caf469cab801b731843";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_CONNECTION_FIND_SHA.
pub(super) const PVEHK_CONNECTION_FIND_SHA: &CStr =
    c"4d01bfc7c99eaaccf9be672ddaad51a275a940258a37c6cb20033d98910357fa";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_DOCKED_SHA.
pub(super) const PVEHK_DOCKED_SHA: &CStr =
    c"0122c090f3b4047b9ade0772cf0e131d122b02794d89aef09c6d7e4ca5649fa2";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_ARRIVED_SHA.
pub(super) const PVEHK_ARRIVED_SHA: &CStr =
    c"af84c27d9efd9e487504a551eea3e57a3afb102e4c1b431c0f135133472efad5";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_DOCK_STEP_SHA.
pub(super) const PVEHK_DOCK_STEP_SHA: &CStr =
    c"33fcd7d1956a1bc1e9f66c6fc0c0f768a0cbcf4a44c52b28be018a97e3409477";

/// The digest C's c_kept_suit_entry.h checks under the name PVEHK_DOCK_GATE_SHA.
pub(super) const PVEHK_DOCK_GATE_SHA: &CStr =
    c"b7872ef6dff4fd3fecfe8e0a3e5bc9e0223ad031daa3bef72e7e5f66ccb96641";
