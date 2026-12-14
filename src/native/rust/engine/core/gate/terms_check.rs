//! The sites the gate owns: every patched word of the gate and the modules still holds our bytes (checked
//! every gate tick, stop 3), and at a stop the first term that failed, by its text (gate.unowned). C keeps
//! two lists that differ by three terms (gate_sites_owned has cplay's and nmesh's, gate_sites_unowned has
//! sinit's): one table here, each term marked with the lists that hold it, in C's order; the texts are C's,
//! byte for byte.
use core::ffi::CStr;

use x4::{CText, image};

use super::c_api;
use super::types::{DT_BRANCH_NOP, DT_BRANCH_RVA, DT_GUARD_RVA, DT_WORD_RVA, PATH_WORD_RVA, WORD_RVA};

/// Which of C's two lists holds a term.
#[derive(Clone, Copy, PartialEq, Eq)]
enum In {
    /// Both.
    Both,
    /// gate_sites_owned only.
    Owned,
    /// gate_sites_unowned only.
    Unowned,
}

/// One term of C's lists.
struct Term {
    /// C's text for it in gate_sites_unowned (made up as C's style for the two owned-only terms).
    text: &'static CStr,
    /// The lists that hold it.
    check: In,
    /// True: the site is not ours.
    lost: fn() -> bool,
}

/// A term of both lists.
const fn both(text: &'static CStr, lost: fn() -> bool) -> Term {
    Term { text, check: In::Both, lost }
}

/// A term of gate_sites_owned only (C has no text for it).
const fn owned_only(text: &'static CStr, lost: fn() -> bool) -> Term {
    Term { text, check: In::Owned, lost }
}

/// A term of gate_sites_unowned only.
const fn unowned_only(text: &'static CStr, lost: fn() -> bool) -> Term {
    Term { text, check: In::Unowned, lost }
}

/// The 16 bytes at a 9.00 RVA as two words (low, high), as C's `unsigned __int128` compare reads them.
fn word_u128(rva: u32) -> (u64, u64) {
    let at = image::address(rva);
    (at.load_plain::<u64>(), at.offset(8).load_plain::<u64>())
}

/// C's terms in C's order.
static TERMS: [Term; 105] = [
    both(c"*(uint64_t*)(image+WORD_RVA)!=patched_word", || {
        image::address(WORD_RVA).load_plain::<u64>() != c_api::patched_word_c()
    }),
    both(c"(path_installed && *(unsigned __int128*)(image+0xef4610)!=path_patched)", || {
        c_api::path_installed_c() != 0
            && word_u128(PATH_WORD_RVA) != (c_api::path_patched_lo_c(), c_api::path_patched_hi_c())
    }),
    both(c"!travel_owned()", || c_api::travel_owned_c() == 0),
    both(c"!ppar_owned()", || c_api::ppar_owned_c() == 0),
    both(c"!tsnap_owned()", || c_api::tsnap_owned_c() == 0),
    both(c"!pilot_owned()", || c_api::pilot_owned_c() == 0),
    both(c"(ship_installed && *(void**)(image+SHIP_ENTRY)!=(void*)ship_move)", || {
        c_api::ship_installed_c() != 0
            && image::address(c_api::ship_entry_c()).load_plain::<u64>() != c_api::ship_move_at_c()
    }),
    both(c"!ship_ml_owned()", || c_api::ship_ml_owned_c() == 0),
    both(c"!weapon_owned()", || c_api::weapon_owned_c() == 0),
    both(c"!bullet_owned()", || c_api::bullet_owned_c() == 0),
    both(c"!bullet_cadence_owned()", || c_api::bullet_cadence_owned_c() == 0),
    both(c"!speak_timer_owned()", || c_api::speak_timer_owned_c() == 0),
    both(c"!cr_owned()", || c_api::cr_owned_c() == 0),
    both(c"!nav_cadence_owned()", || c_api::nav_cadence_owned_c() == 0),
    both(c"!nav_player_owned()", || c_api::nav_player_owned_c() == 0),
    both(c"!ss_owned()", || c_api::ss_owned_c() == 0),
    both(c"!pt_owned()", || c_api::pt_owned_c() == 0),
    both(c"!wr_owned()", || c_api::wr_owned_c() == 0),
    both(c"!iorder_owned()", || c_api::iorder_owned_c() == 0),
    both(c"!gshadow_owned()", || c_api::gshadow_owned_c() == 0),
    both(c"!gplay_owned()", || c_api::gplay_owned_c() == 0),
    both(c"!gturn_owned()", || c_api::gturn_owned_c() == 0),
    unowned_only(c"!sinit_owned()", || c_api::sinit_owned_c() == 0),
    both(c"!corient_owned()", || c_api::corient_owned_c() == 0),
    both(c"!tz_owned()", || c_api::tz_owned_c() == 0),
    both(c"!gwide_owned()", || c_api::gwide_owned_c() == 0),
    both(c"!view_owned()", || c_api::view_owned_c() == 0),
    both(c"!mt_owned()", || c_api::mt_owned_c() == 0),
    both(c"!rc_owned()", || c_api::rc_owned_c() == 0),
    both(c"!wfire_owned()", || c_api::wfire_owned_c() == 0),
    both(c"!motion_order_owned()", || c_api::motion_order_owned_c() == 0),
    both(c"!ptrace_owned()", || c_api::ptrace_owned_c() == 0),
    both(c"!sorder_owned()", || c_api::sorder_owned_c() == 0),
    owned_only(c"!cplay_owned()", || c_api::cplay_owned_c() == 0),
    both(c"!erng_owned()", || c_api::erng_owned_c() == 0),
    both(c"!eev_owned()", || c_api::eev_owned_c() == 0),
    both(c"!brng_owned()", || c_api::brng_owned_c() == 0),
    both(c"!spr_owned()", || c_api::spr_owned_c() == 0),
    both(c"!ul_owned()", || c_api::ul_owned_c() == 0),
    both(c"!noct_owned()", || c_api::noct_owned_c() == 0),
    owned_only(c"!nmesh_owned()", || c_api::nmesh_owned_c() == 0),
    both(c"!pmath_owned()", || c_api::pmath_owned_c() == 0),
    both(c"!spo_owned()", || c_api::spo_owned_c() == 0),
    both(c"!nrw_owned()", || c_api::nrw_owned_c() == 0),
    both(c"!wai_owned()", || c_api::wai_owned_c() == 0),
    both(c"!scw_owned()", || c_api::scw_owned_c() == 0),
    both(c"!navs_owned()", || c_api::navs_owned_c() == 0),
    both(c"!xrcp_owned()", || c_api::xrcp_owned_c() == 0),
    both(c"!fpenv_owned()", || c_api::fpenv_owned_c() == 0),
    both(c"!pdec_owned()", || c_api::pdec_owned_c() == 0),
    both(c"!pbud_owned()", || c_api::pbud_owned_c() == 0),
    both(c"!ptf_owned()", || c_api::ptf_owned_c() == 0),
    both(c"!bpose_owned()", || c_api::bpose_owned_c() == 0),
    both(c"!sw_owned()", || c_api::sw_owned_c() == 0),
    both(c"!ll_owned()", || c_api::ll_owned_c() == 0),
    both(c"!oc_owned()", || c_api::oc_owned_c() == 0),
    both(c"!po_owned()", || c_api::po_owned_c() == 0),
    both(c"!ma_owned()", || c_api::ma_owned_c() == 0),
    both(c"!br_owned()", || c_api::br_owned_c() == 0),
    both(c"!eco_owned()", || c_api::eco_owned_c() == 0),
    both(c"(attention_installed && *(uint64_t*)(image+ATTENTION_ENTRY)!=attention_patched_word)", || {
        c_api::attention_installed_c() != 0
            && image::address(c_api::attention_entry_c()).load_plain::<u64>()
                != c_api::attention_patched_word_c()
    }),
    both(c"(mass_installed && *(uint64_t*)(image+MASS_ENTRY)!=mass_patched_word)", || {
        c_api::mass_installed_c() != 0
            && image::address(c_api::mass_entry_c()).load_plain::<u64>() != c_api::mass_patched_word_c()
    }),
    both(c"(death_installed && *(void**)(image+DEATH_ENTRY)!=(void*)death_listener)", || {
        c_api::death_installed_c() != 0
            && image::address(c_api::death_entry_c()).load_plain::<u64>() != c_api::death_listener_at_c()
    }),
    both(c"(death_installed && !death_all_owned())", || {
        c_api::death_installed_c() != 0 && c_api::death_all_owned_c() == 0
    }),
    both(c"(params_installed && *(unsigned __int128*)(image+PARAMS_ENTRY)!=params_patched_word)", || {
        c_api::params_installed_c() != 0
            && word_u128(c_api::params_entry_c())
                != (c_api::params_patched_word_lo_c(), c_api::params_patched_word_hi_c())
    }),
    both(c"(nav_installed && *(void**)(image+NAV_ENTRY)!=(void*)nav_move)", || {
        c_api::nav_installed_c() != 0
            && image::address(c_api::nav_entry_c()).load_plain::<u64>() != c_api::nav_move_at_c()
    }),
    both(c"(velocity_installed && *(void**)(image+VELOCITY_ENTRY)!=(void*)velocity_move)", || {
        c_api::velocity_installed_c() != 0
            && image::address(c_api::velocity_entry_c()).load_plain::<u64>() != c_api::velocity_move_at_c()
    }),
    both(c"(shape_installed && *(uint64_t*)(image+SHAPE_ENTRY)!=shape_patched_word)", || {
        c_api::shape_installed_c() != 0
            && image::address(c_api::shape_entry_c()).load_plain::<u64>() != c_api::shape_patched_word_c()
    }),
    both(c"(agent_installed && *(int32_t*)(image+AGENT_REL)!=agent_patched_rel)", || {
        c_api::agent_installed_c() != 0
            && image::address(c_api::agent_rel_c()).load_plain::<i32>() != c_api::agent_patched_rel_c()
    }),
    both(c"(ai_installed && *(unsigned __int128*)(image+AI_WORD)!=ai_patched_word)", || {
        c_api::ai_installed_c() != 0
            && word_u128(c_api::ai_word_c()) != (c_api::ai_patched_word_lo_c(), c_api::ai_patched_word_hi_c())
    }),
    both(c"(radar_installed && *(void**)(image+RADAR_ENTRY)!=(void*)radar_handler)", || {
        c_api::radar_installed_c() != 0
            && image::address(c_api::radar_entry_c()).load_plain::<u64>() != c_api::radar_handler_at_c()
    }),
    both(c"(interrupt_installed && *(uint64_t*)(image+INTERRUPT_ENTRY)!=interrupt_patched_word)", || {
        c_api::interrupt_installed_c() != 0
            && image::address(c_api::interrupt_entry_c()).load_plain::<u64>()
                != c_api::interrupt_patched_word_c()
    }),
    both(c"!script_rng_owned()", || c_api::script_rng_owned_c() == 0),
    both(c"!md_timed_owned()", || c_api::md_timed_owned_c() == 0),
    both(c"!boot_hold_owned()", || c_api::boot_hold_owned_c() == 0),
    both(c"!md_resume_owned()", || c_api::md_resume_owned_c() == 0),
    both(c"!find_order_owned()", || c_api::find_order_owned_c() == 0),
    both(c"!region_rng_owned()", || c_api::region_rng_owned_c() == 0),
    both(c"!ai_wait_owned()", || c_api::ai_wait_owned_c() == 0),
    both(c"!spawn_rng_owned()", || c_api::spawn_rng_owned_c() == 0),
    both(c"!gdl_owned()", || c_api::gdl_owned_c() == 0),
    both(
        c"(interrupt_step_installed && *(uint64_t*)(image+INTERRUPT_STEP_ENTRY)!=interrupt_step_patc",
        || {
            c_api::interrupt_step_installed_c() != 0
                && image::address(c_api::interrupt_step_entry_c()).load_plain::<u64>()
                    != c_api::interrupt_step_patched_word_c()
        },
    ),
    both(
        c"(nested_action_installed && *(unsigned __int128*)(image+NESTED_ACTION_WORD)!=nested_action",
        || {
            c_api::nested_action_installed_c() != 0
                && word_u128(c_api::nested_action_word_c())
                    != (c_api::nested_action_patched_lo_c(), c_api::nested_action_patched_hi_c())
        },
    ),
    both(c"(npc_exec_installed && *(uint64_t*)(image+NPC_EXEC_ENTRY)!=npc_exec_patched_word)", || {
        c_api::npc_exec_installed_c() != 0
            && image::address(c_api::npc_exec_entry_c()).load_plain::<u64>()
                != c_api::npc_exec_patched_word_c()
    }),
    both(c"(npc_speak_installed && *(uint64_t*)(image+NPC_SPEAK_ENTRY)!=npc_speak_patched_word)", || {
        c_api::npc_speak_installed_c() != 0
            && image::address(c_api::npc_speak_entry_c()).load_plain::<u64>()
                != c_api::npc_speak_patched_word_c()
    }),
    both(
        c"(npc_enqueue_installed && *(uint64_t*)(image+NPC_ENQUEUE_ENTRY)!=npc_enqueue_patched_word)",
        || {
            c_api::npc_enqueue_installed_c() != 0
                && image::address(c_api::npc_enqueue_entry_c()).load_plain::<u64>()
                    != c_api::npc_enqueue_patched_word_c()
        },
    ),
    both(c"(npc_finish_installed && *(uint64_t*)(image+NPC_FINISH_ENTRY)!=npc_finish_patched_word)", || {
        c_api::npc_finish_installed_c() != 0
            && image::address(c_api::npc_finish_entry_c()).load_plain::<u64>()
                != c_api::npc_finish_patched_word_c()
    }),
    both(c"(npc_ready_installed && *(unsigned __int128*)(image+NPC_READY_WORD)!=npc_ready_patched)", || {
        c_api::npc_ready_installed_c() != 0
            && word_u128(c_api::npc_ready_word_c())
                != (c_api::npc_ready_patched_lo_c(), c_api::npc_ready_patched_hi_c())
    }),
    both(
        c"(npc_deadline_installed && *(unsigned __int128*)(image+NPC_DEADLINE_WORD)!=npc_deadline_pa",
        || {
            c_api::npc_deadline_installed_c() != 0
                && word_u128(c_api::npc_deadline_word_c())
                    != (c_api::npc_deadline_patched_lo_c(), c_api::npc_deadline_patched_hi_c())
        },
    ),
    both(
        c"(world_identity_installed && *(uint64_t*)(image+WORLD_IDENTITY_ENTRY)!=world_identity_patc",
        || {
            c_api::world_identity_installed_c() != 0
                && image::address(c_api::world_identity_entry_c()).load_plain::<u64>()
                    != c_api::world_identity_patched_word_c()
        },
    ),
    both(c"(created_installed && *(uint64_t*)(image+CREATED_ENTRY)!=created_patched_word)", || {
        c_api::created_installed_c() != 0
            && image::address(c_api::created_entry_c()).load_plain::<u64>() != c_api::created_patched_word_c()
    }),
    both(c"(rid_installed && *(uint64_t*)(image+RID_REMOVE_ENTRY)!=rid_patched_word)", || {
        c_api::rid_installed_c() != 0
            && image::address(c_api::rid_remove_entry_c()).load_plain::<u64>() != c_api::rid_patched_word_c()
    }),
    both(
        c"(interrupt_event_installed && *(void**)(image+INTERRUPT_EVENT_ENTRY)!=(void*)interrupt_eve",
        || {
            c_api::interrupt_event_installed_c() != 0
                && image::address(c_api::interrupt_event_entry_c()).load_plain::<u64>()
                    != c_api::interrupt_event_at_c()
        },
    ),
    both(c"(damage_installed && *(uint64_t*)(image+DAMAGE_ENTRY)!=damage_patched_word)", || {
        c_api::damage_installed_c() != 0
            && image::address(c_api::damage_entry_c()).load_plain::<u64>() != c_api::damage_patched_word_c()
    }),
    both(c"(contact_installed && *(uint64_t*)(image+CONTACT_ENTRY)!=contact_patched_word)", || {
        c_api::contact_installed_c() != 0
            && image::address(c_api::contact_entry_c()).load_plain::<u64>() != c_api::contact_patched_word_c()
    }),
    both(
        c"(contact_properties_installed && *(uint64_t*)(image+CONTACT_PROPERTIES_ENTRY)!=contact_pro",
        || {
            c_api::contact_properties_installed_c() != 0
                && image::address(c_api::contact_properties_entry_c()).load_plain::<u64>()
                    != c_api::contact_properties_patched_word_c()
        },
    ),
    both(c"(gravidar_installed && *(uint64_t*)(image+GRAVIDAR_WORD)!=gravidar_patched_word)", || {
        c_api::gravidar_installed_c() != 0
            && image::address(c_api::gravidar_word_c()).load_plain::<u64>()
                != c_api::gravidar_patched_word_c()
    }),
    both(c"(gravidar_unit_installed && *(void**)(image+GRAVIDAR_UNIT_ENTRY)!=(void*)gravidar_unit)", || {
        c_api::gravidar_unit_installed_c() != 0
            && image::address(c_api::gravidar_unit_entry_c()).load_plain::<u64>()
                != c_api::gravidar_unit_at_c()
    }),
    both(c"(flight_installed && *(void**)(image+FLIGHT_ENTRY)!=(void*)flight_update)", || {
        c_api::flight_installed_c() != 0
            && image::address(c_api::flight_entry_c()).load_plain::<u64>() != c_api::flight_update_at_c()
    }),
    both(c"!seta_speed_ok()", || c_api::seta_speed_ok_c() == 0),
    both(c"(flight_ctor_installed && *(uint64_t*)(image+FLIGHT_CTOR)!=flight_ctor_patched_word)", || {
        c_api::flight_ctor_installed_c() != 0
            && image::address(c_api::flight_ctor_c()).load_plain::<u64>()
                != c_api::flight_ctor_patched_word_c()
    }),
    both(
        c"(event_order_installed && *(uint64_t*)(image+EVENT_ORDER_SITE)!=event_order_patched_word)",
        || {
            c_api::event_order_installed_c() != 0
                && image::address(c_api::event_order_site_c()).load_plain::<u64>()
                    != c_api::event_order_patched_word_c()
        },
    ),
    both(c"*(unsigned short*)(image+0xfa3302)!=0x9066", || {
        image::address(DT_BRANCH_RVA).load_plain::<u16>() != DT_BRANCH_NOP
    }),
    both(c"*(double*)(image+0x6adfc60)!=gate_tick_dt()", || {
        image::address(DT_WORD_RVA).load_plain::<f64>() != c_api::tick_dt()
    }),
    both(c"*(unsigned char*)(image+0x6adfc58)", || image::address(DT_GUARD_RVA).load_plain::<u8>() != 0),
];

/// C's gate_sites_owned: no term of its list failed (the first failure ends the test, as C's `||`).
pub fn owned() -> bool {
    !TERMS.iter().any(|term| term.check != In::Unowned && (term.lost)())
}

/// C's gate_sites_unowned: the text of the first failed term of its list; NULL when all are owned.
pub fn unowned() -> CText {
    TERMS
        .iter()
        .find(|term| term.check != In::Owned && (term.lost)())
        .map_or(CText::NULL, |term| CText::of(term.text))
}
