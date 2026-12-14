//! The package's portable digest: a client-independent text of the captured tables (native_gate_join.py
//! portable_text) hashed with SHA-256, its first 16 bytes announced: every saver of one step must announce the same.
//! One line per CTX, WAKE and VEC record, the MD records in their due order, the fixture's views when the session
//! bound one; from version 2 on one line per world section (its count and the SHA-256 of its records), for SOLVER,
//! GRAV, SPLM, GRAVP and GRAVQ only which objects they hold (their bytes stay out until two savers agree on them).
use core::fmt::{self, Write};

use super::c_api::{PortableSha, Section, Tables};

/// C's `char line[192]`: room for the longest line (about 110 bytes) and its 0.
const LINE_BYTES: usize = 192;

/// The fixture actors whose views the FIXTURE line holds (C's 12: sizeof(gate.fixture) / 4).
const FIXTURE_ACTORS: u32 = 12;

/// The digest's bytes the package announces (C's memcpy(out, full, 16)).
pub const PORTABLE_BYTES: usize = 16;

/// The package version that brought SOLVER (which Agents hold a solver and under which model).
const VERSION_SOLVER: u32 = 10;

/// The package version that brought GRAV (which Gravidar units, of which kind, how many contacts per list).
const VERSION_GRAV: u32 = 11;

/// The package version that brought SPLM, GRAVN, GRAVP and GRAVQ.
const VERSION_SPLM: u32 = 12;

/// The package version that brought JOBE (the job engine's schedule, all of it).
const VERSION_JOBE: u32 = 13;

/// The sections hashed whole, in C's order, with the package version that brought each.
const WHOLE_SECTIONS: [(u32, &str, Section); 16] = [
    (2, "HEALTH", Section::Health),
    (2, "POSE", Section::Pose),
    (3, "SHIELD", Section::Shield),
    (3, "NAV", Section::Nav),
    (3, "ATTN", Section::Attn),
    (3, "KEYS", Section::Keys),
    (4, "PATH", Section::Path),
    (4, "REGION", Section::Region),
    (5, "FLIGHT", Section::Flight),
    (5, "SPLINE", Section::Spline),
    (6, "AGENT", Section::Agent),
    (7, "ROUTE", Section::Route),
    (8, "PARAM", Section::Param),
    (8, "DOCK", Section::Dock),
    (9, "STEER", Section::Steer),
    (9, "STEERPT", Section::Steerpt),
];

/// One line of the text (C's snprintf into `line`): never longer than LINE_BYTES - 1 for these formats.
struct Line {
    /// The text so far.
    bytes: [u8; LINE_BYTES],
    /// Its length.
    length: usize,
}

impl Line {
    /// An empty line.
    fn new() -> Self {
        Line { bytes: [0; LINE_BYTES], length: 0 }
    }

    /// The text written.
    fn text(&self) -> &[u8] {
        &self.bytes[..self.length]
    }
}

impl Write for Line {
    /// The piece appended; refused past the room (no format here comes near it).
    fn write_str(&mut self, piece: &str) -> fmt::Result {
        let end = self.length + piece.len();
        if end >= LINE_BYTES {
            return Err(fmt::Error);
        }
        self.bytes[self.length..end].copy_from_slice(piece.as_bytes());
        self.length = end;
        Ok(())
    }
}

/// `arguments` formatted as one line and hashed into `digest` (C's snprintf + lockstep_sha256_update).
fn hash_line(digest: &mut PortableSha, arguments: fmt::Arguments<'_>) {
    let mut line = Line::new();
    let _ = line.write_fmt(arguments);
    digest.update(line.text());
}

/// The SHA-256 of `bytes` as 64 lowercase hex digits (C's lockstep_sha256 + hex32).
struct Hex([u8; 32]);

impl Hex {
    /// The digest of `bytes` in one go (lockstep_sha256).
    fn of(bytes: &[u8]) -> Self {
        let mut sha = PortableSha::start();
        sha.update(bytes);
        Self::finish(sha)
    }

    /// The digest a running context ends with (lockstep_sha256_final).
    fn finish(mut sha: PortableSha) -> Self {
        let mut out = [0u8; 32];
        sha.finish(&mut out);
        Hex(out)
    }
}

impl fmt::Display for Hex {
    /// hex32: two lowercase digits per byte.
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        self.0.iter().try_for_each(|byte| write!(f, "{byte:02x}"))
    }
}

/// "<name>|<count>|<hex>" of one section hashed whole (C's v3[] loops and the single sections).
fn hash_whole(digest: &mut PortableSha, tables: Tables, name: &str, section: Section) {
    let records = tables.records(section);
    hash_line(digest, format_args!("{name}|{}|{}\n", records.count, Hex::of(records.bytes)));
}

/// C's join_portable: the portable digest of `tables` into `out`; false (out untouched) when the heap refuses the
/// MD records' sorted copy.
pub fn portable(tables: Tables, out: &mut [u8; PORTABLE_BYTES]) -> bool {
    let mut digest = PortableSha::start();
    for r in tables.ctx() {
        hash_line(
            &mut digest,
            format_args!("CTX|{}|{:016x}|{:016x}|{}\n", r.klass, r.owner, r.script, r.version),
        );
    }
    for r in tables.wake() {
        hash_line(
            &mut digest,
            format_args!(
                "WAKE|{}|{:016x}|{:016x}|{}|{:016x}|{}\n",
                r.klass, r.owner, r.script, r.version, r.due, r.reason
            ),
        );
    }
    for r in tables.vec() {
        hash_line(
            &mut digest,
            format_args!(
                "VEC|{}|{}|{}|{:016x}|{:016x}|{}|{}\n",
                r.vector, r.position, r.klass, r.owner, r.script, r.version, r.mask
            ),
        );
    }
    let Some(sorted) = tables.md_sorted() else {
        return false;
    };
    for r in sorted.records() {
        hash_line(
            &mut digest,
            format_args!(
                "MD|{:016x}|{:016x}|{}|{}|{}|{:016x}|{:016x}\n",
                r.name, r.root, r.ordinal, r.kind, r.state, r.activation, r.time
            ),
        );
    }
    sorted.free();
    // The snapshot fixture's views: a line only when the session bound a fixture (packages without one keep their
    // digest).
    if tables.fixture_any() {
        let mut line = Line::new();
        let _ = line.write_str("FIXTURE|");
        for a in 0..FIXTURE_ACTORS {
            let _ = write!(line, "{}", tables.fixture_view(a) % 10);
        }
        let _ = line.write_str("\n");
        digest.update(line.text());
    }
    let version = tables.version();
    for (since, name, section) in WHOLE_SECTIONS {
        if version >= since {
            hash_whole(&mut digest, tables, name, section);
        }
    }
    if version >= VERSION_SOLVER {
        let mut ids = PortableSha::start();
        for i in 0..tables.solver_count() {
            ids.update(&tables.solver_portable(i).to_le_bytes());
            ids.update(&tables.solver_kind(i).to_le_bytes());
        }
        hash_line(&mut digest, format_args!("SOLVER|{}|{}\n", tables.solver_count(), Hex::finish(ids)));
    }
    if version >= VERSION_GRAV {
        let mut ids = PortableSha::start();
        for i in 0..tables.grav_count() {
            ids.update(&tables.grav_portable(i).to_le_bytes());
            ids.update(&tables.grav_kind(i).to_le_bytes());
            ids.update(tables.grav_contacts(i));
        }
        let (units, contacts, scans) = (tables.grav_count(), tables.gravc_count(), tables.gravs_count());
        hash_line(&mut digest, format_args!("GRAV|{units}|{contacts}|{scans}|{}\n", Hex::finish(ids)));
    }
    if version >= VERSION_SPLM {
        let mut ids = PortableSha::start();
        for i in 0..tables.splm_count() {
            ids.update(&tables.splm_portable(i).to_le_bytes());
            ids.update(tables.splm_entries(i));
            ids.update(&tables.splm_requests(i).to_le_bytes());
            ids.update(tables.splm_segments(i));
            ids.update(tables.splm_pairs(i));
        }
        let (models, entries, segments) = (tables.splm_count(), tables.splme_count(), tables.splmseg_count());
        hash_line(&mut digest, format_args!("SPLM|{models}|{entries}|{segments}|{}\n", Hex::finish(ids)));
        hash_whole(&mut digest, tables, "GRAVN", Section::Gravn);
        let mut poses = PortableSha::start();
        for i in 0..tables.gravp_count() {
            poses.update(&tables.gravp_portable(i).to_le_bytes());
            poses.update(tables.gravp_view(i));
        }
        hash_line(&mut digest, format_args!("GRAVP|{}|{}\n", tables.gravp_count(), Hex::finish(poses)));
        let mut queue = PortableSha::start();
        for i in 0..tables.gravq_count() {
            queue.update(tables.gravq_head(i));
        }
        hash_line(&mut digest, format_args!("GRAVQ|{}|{}\n", tables.gravq_count(), Hex::finish(queue)));
        if version >= VERSION_JOBE {
            hash_whole(&mut digest, tables, "JOBE", Section::Jobe);
            // EVQT stays out: two savers' pending events differ, each client has its own player objects.
        }
    }
    let mut full = [0u8; 32];
    digest.finish(&mut full);
    out.copy_from_slice(&full[..PORTABLE_BYTES]);
    true
}
