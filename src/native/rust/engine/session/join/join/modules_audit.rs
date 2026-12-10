//! The module audit (the MODULES section): which armed modules the package carries, one "<name>=<status>" line each.
//! Status: serialized (in the package), superseded (a load-time draw the package overwrites), stateless (per-tick
//! keys or a flag: no state carries from one tick to the next), unsupported (state the package lacks), unaudited
//! (not classified yet: a strict join refuses it).
use x4::crt::CBlock;

use super::c_api::{TablesOut, module_armed, runtime_ids_set};

/// A module's join status.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Status {
    /// In the package.
    Serialized,
    /// A load-time draw the package overwrites.
    Superseded,
    /// No state carries from one tick to the next.
    Stateless,
    /// State the package lacks.
    Unsupported,
    /// Not classified yet.
    Unaudited,
    /// runtime_ids: serialized in RID_SET mode, else stateless.
    RuntimeIds,
}

impl Status {
    /// The status's text in the section.
    fn text(self) -> &'static str {
        match self {
            Status::Serialized => "serialized",
            Status::Superseded => "superseded",
            Status::Stateless => "stateless",
            Status::Unsupported => "unsupported",
            Status::Unaudited => "unaudited",
            Status::RuntimeIds => {
                if runtime_ids_set() {
                    "serialized"
                } else {
                    "stateless"
                }
            }
        }
    }
}

/// The audited modules in the section's order with their status (C's modules[]; the comments are C's: ai_schedule:
/// the Gravidar round-robin cursor is not captured; region_rng: per-tick keys, the damage fields' pass times are
/// REGION (v4); version 3: attention levels and dues (ATTN), the first-call tables of attention_all and the fixture
/// (KEYS 1, 4), the navigation dues and banks (NAV), the fixture's first refresh and the cadence's tables (KEYS 5, 2,
/// 3); character_play: per-tick keys, the loads make residency alike; path_parallel: the walk is retaken every pass).
const MODULES: [(&str, Status); 81] = [
    ("world_identities", Status::Serialized),
    ("created_identities", Status::Serialized),
    ("portable_created", Status::Stateless),
    ("runtime_ids", Status::RuntimeIds),
    ("ai_wait_rng", Status::Superseded),
    ("md_resume_rng", Status::Superseded),
    ("ai_schedule", Status::Unsupported),
    ("boot_hold", Status::Unaudited),
    ("md_timed_rng", Status::Unaudited),
    ("script_rng", Status::Unaudited),
    ("find_order", Status::Unaudited),
    ("region_rng", Status::Serialized),
    ("spawn_rng", Status::Unaudited),
    ("gravidar_deadlines", Status::Unaudited),
    ("speech_time", Status::Unaudited),
    ("event_order", Status::Unaudited),
    ("event_rng", Status::Unaudited),
    ("attention", Status::Serialized),
    ("nav", Status::Serialized),
    ("nav_cadence", Status::Serialized),
    ("nav_player", Status::Unaudited),
    ("nav_octree", Status::Unaudited),
    ("nav_mesh", Status::Unaudited),
    ("mass_traffic", Status::Unaudited),
    ("character_play", Status::Stateless),
    ("region_camera", Status::Unaudited),
    ("view_points", Status::Unaudited),
    ("hybrid", Status::Unaudited),
    ("travel", Status::Unaudited),
    ("path_parallel", Status::Stateless),
    ("travel_snapshot", Status::Unaudited),
    ("path_determinism", Status::Serialized),
    ("pilot", Status::Unaudited),
    ("command_order", Status::Unaudited),
    ("bullet_cadence", Status::Unaudited),
    ("speak_timer", Status::Unaudited),
    ("render_rng", Status::Unaudited),
    ("weapon_fire", Status::Unaudited),
    ("engine_rng", Status::Unaudited),
    ("build_rng", Status::Unaudited),
    ("ship_sound", Status::Unaudited),
    ("player_timer", Status::Unaudited),
    ("hazard_check", Status::Stateless),
    ("warp_rng", Status::Unaudited),
    ("tempzone_order", Status::Unaudited),
    ("gravidar_wide", Status::Unaudited),
    ("supply_rows", Status::Unaudited),
    ("ui_lazy", Status::Unaudited),
    ("portable_math", Status::Unaudited),
    ("exact_reciprocal", Status::Unaudited),
    ("fp_env", Status::Unaudited),
    ("decimal", Status::Unaudited),
    ("path_budget", Status::Serialized),
    ("path_transforms", Status::Unaudited),
    ("body_pose", Status::Unaudited),
    ("supply_wants", Status::Unaudited),
    ("loadout_order", Status::Unaudited),
    ("order_canon", Status::Unaudited),
    ("pick_order", Status::Unaudited),
    ("macro_arena", Status::Unaudited),
    ("economy_load", Status::Unaudited),
    ("fp_redirect", Status::Unaudited),
    ("physics_trace", Status::Unaudited),
    ("shape_order", Status::Unaudited),
    ("radar", Status::Unaudited),
    ("gravidar", Status::Unaudited),
    ("interrupt", Status::Unaudited),
    ("damage", Status::Unaudited),
    ("contact", Status::Unaudited),
    ("ai", Status::Unaudited),
    ("agent", Status::Unaudited),
    ("ship", Status::Unaudited),
    ("weapon", Status::Unaudited),
    ("params", Status::Unaudited),
    ("velocity", Status::Unaudited),
    ("shape", Status::Unaudited),
    ("bullet", Status::Unaudited),
    ("death", Status::Unaudited),
    ("mass", Status::Unaudited),
    ("flight", Status::Unaudited),
    ("spline", Status::Unaudited),
];

/// The section's first block (C's join_put from none: 64 KiB, doubled until it fits).
const BUFFER_FIRST: usize = 65536;

/// A line's buffer (C's char line[96]).
const LINE_BYTES: usize = 96;

/// The section's text as C's join_buf grows it (realloc; a refused growth stops every later put).
struct Buffer {
    /// The block (None before the first put or when the first growth failed).
    data: Option<CBlock<u8>>,
    /// Bytes written.
    size: usize,
    /// The block's size.
    cap: usize,
    /// A growth failed.
    failed: bool,
}

impl Buffer {
    /// C's join_put: `bytes` appended, the block grown first when they do not fit.
    fn put(&mut self, bytes: &[u8]) {
        if self.failed {
            return;
        }
        let n = bytes.len();
        if self.size + n > self.cap {
            let mut next = if self.cap != 0 { self.cap } else { BUFFER_FIRST };
            while next < self.size + n {
                next *= 2;
            }
            let grown = match self.data {
                Some(block) => block.resize(next),
                None => CBlock::allocate(next),
            };
            let Some(block) = grown else {
                self.failed = true;
                return;
            };
            self.data = Some(block);
            self.cap = next;
        }
        let at = self.size;
        self.data.expect("join module audit buffer").with_mut(|all| all[at..at + n].copy_from_slice(bytes));
        self.size += n;
    }
}

/// C's join_audit: the MODULES section of `t` written anew (one line per armed module) and the count of unsupported
/// or unaudited ones, which is also the GATE record's unsupported.
pub fn audit(t: TablesOut) -> u32 {
    let armed: [bool; MODULES.len()] = core::array::from_fn(|i| module_armed(MODULES[i].0));
    t.modules_clear();
    let mut buffer = Buffer { data: None, size: 0, cap: 0, failed: false };
    let mut bad: u32 = 0;
    for (i, &(name, status)) in MODULES.iter().enumerate() {
        if !armed[i] {
            continue;
        }
        let mut line = [0u8; LINE_BYTES];
        let n = line_write(&mut line, name, status.text());
        buffer.put(&line[..n]);
        t.modules_count_bump();
        if status == Status::Unsupported || status == Status::Unaudited {
            bad += 1;
        }
    }
    t.modules_set(buffer.data, buffer.size);
    t.unsupported_set(bad);
    bad
}

/// "<name>=<status>\n" into `line` (C's snprintf of it; every line fits): its length.
fn line_write(line: &mut [u8], name: &str, status: &str) -> usize {
    let mut n = 0;
    for part in [name.as_bytes(), b"=", status.as_bytes(), b"\n"] {
        line[n..n + part.len()].copy_from_slice(part);
        n += part.len();
    }
    n
}
