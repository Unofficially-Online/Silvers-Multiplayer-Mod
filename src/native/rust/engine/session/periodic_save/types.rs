//! The periodic save's records in C's layouts (psave_state, psave_job), its states and its numbers.
use core::ffi::{c_char, c_int};

use x4::thread::Handle;
use x4::{AtomicI32, Cell};

/// Nothing armed (PSAVE_IDLE).
pub const IDLE: i32 = 0;
/// Armed for a tick (PSAVE_ARMED).
pub const ARMED: i32 = 1;
/// A job's hash and drop are done (PSAVE_DONE).
pub const DONE: i32 = 2;
/// The arming or a job failed (PSAVE_FAILED).
pub const FAILED: i32 = 3;
/// X4's save was made (PSAVE_SAVED).
pub const SAVED: i32 = 4;
/// A job hashes (PSAVE_HASHING).
pub const HASHING: i32 = 5;

/// The states' names in the result row, by state (C's psave_states).
pub const STATE_NAMES: [&str; 6] = ["idle", "armed", "done", "failed", "saved", "hashing"];

/// Jobs with a thread (PSAVE_JOBS); one more, the last, hashes on the step.
pub const JOBS: usize = 8;

/// Wide characters of a Windows path buffer (MAX_PATH).
pub const PATH_UNITS: usize = 260;

/// Bytes the save folder's volume must have free before gzip runs off the step (PSAVE_GZIP_FREE, 8 GiB).
pub const GZIP_FREE: u64 = 8 << 30;

/// Bytes of a save's name, "s<T>" (the records' char name[32]).
pub const NAME_BYTES: usize = 32;

/// Bytes of a refusal's text (the records' char why[64]).
pub const WHY_BYTES: usize = 64;

/// Bytes of a file's SHA-256 (the job's unsigned char sha[32]).
pub const SHA_BYTES: usize = 32;

/// Bytes of the file and title texts handed to X4's save (C's char file[48], title[48]).
pub const CALL_TEXT_BYTES: usize = 48;

/// Bytes of a hash in hex with its 0 (C's char sha[65]).
pub const HEX_BYTES: usize = 65;

/// Room the arming leaves after the folder for "mpsave\s<T>.xml.gz" (join_wide's cap MAX_PATH - 48).
pub const FOLDER_ROOM: usize = 48;

/// Bytes of gate.save_file's buffer (the Lua method's char out[64]).
pub const FILE_TEXT_BYTES: usize = 64;

/// Bytes of gate.save_result's buffer (the Lua method's char out[256]).
pub const RESULT_TEXT_BYTES: usize = 256;

/// The quit's save (psave_quit): nothing was armed and no job ran (PSAVE_QUIT_NONE).
pub const QUIT_NONE: i32 = 0;
/// The quit's save: the armed save and every job are done (PSAVE_QUIT_WRITTEN).
pub const QUIT_WRITTEN: i32 = 1;
/// The quit's save: the armed save could not be made, its reason in the row (PSAVE_QUIT_CANCELLED).
pub const QUIT_CANCELLED: i32 = 2;
/// The quit's save: a job still hashed or gzipped at the bound (PSAVE_QUIT_UNFINISHED).
pub const QUIT_UNFINISHED: i32 = 3;
/// The longest the quit waits for the save jobs, in ms (X4's own save of a large game takes about 5 s).
pub const QUIT_WAIT_MS: u64 = 8000;
/// The quit's sleep between two looks at the jobs, in ms.
pub const QUIT_POLL_MS: u32 = 20;
/// Bytes of the quit's EXIT_NOTE row.
pub const QUIT_ROW_BYTES: usize = 320;

/// Windows' THREAD_PRIORITY_BELOW_NORMAL: the jobs' threads.
pub const BELOW_NORMAL: i32 = -1;

/// The largest tick an arming takes (C's 0xffffffffu).
pub const TICK_MOST: u64 = 0xffff_ffff;

/// The largest tick the Lua methods take (C's 4294967295.0).
pub const TICK_MOST_LUA: f64 = 4_294_967_295.0;

/// The engine's checks before the save (C's psave_checks: why, capacity -> 1 go on).
pub type ChecksFn = extern "C" fn(*mut c_char, usize) -> c_int;

/// X4's save of a file with a title (C's psave_save: file, title -> 1 saved).
pub type SaveFn = extern "C" fn(*const c_char, *const c_char) -> c_int;

/// The arming (psave_state): what the next save is, and the last arming's outcome. The UI thread arms, the main
/// thread's boundary saves; the gate keeps the two apart (an arming needs a tick at least two ahead).
#[repr(C)]
pub struct Arming {
    /// IDLE, ARMED, SAVED or FAILED.
    pub state: Cell<i32>,
    /// 1: X4's compression off for the save.
    pub raw: Cell<i32>,
    /// X4's deflate level for the save, 1-9 (0: X4's own).
    pub level: Cell<i32>,
    /// 1: the job gzips the XML X4 wrote.
    pub gzip: Cell<i32>,
    /// The save's tick T.
    pub tick: Cell<u64>,
    /// The older save the job deletes (0 none).
    pub drop: Cell<u64>,
    /// X4's save call's time, microseconds.
    pub save_us: Cell<u64>,
    /// The MoveWorker's TLS block the save runs with.
    pub mw_tls: Cell<usize>,
    /// The profile's save folder, wide, ending in a backslash.
    pub folder: Cell<[u16; PATH_UNITS]>,
    /// "s<T>".
    pub name: Cell<[u8; NAME_BYTES]>,
    /// Why the arming failed ("" none).
    pub why: Cell<[u8; WHY_BYTES]>,
}
x4::cell_struct!(Arming { state, raw, level, gzip, tick, drop, save_us, mw_tls, folder, name, why });

impl Arming {
    /// Nothing armed (a static's zeros).
    pub const fn new() -> Arming {
        Arming {
            state: Cell::new(IDLE),
            raw: Cell::new(0),
            level: Cell::new(0),
            gzip: Cell::new(0),
            tick: Cell::new(0),
            drop: Cell::new(0),
            save_us: Cell::new(0),
            mw_tls: Cell::new(0),
            folder: Cell::new([0; PATH_UNITS]),
            name: Cell::new([0; NAME_BYTES]),
            why: Cell::new([0; WHY_BYTES]),
        }
    }
}

/// A save X4 made (psave_job): its hash and the older save's drop, on its own thread. The job's thread (the kept
/// C job run) writes the result first and the state last (interlocked); the step's side reads the state first.
#[repr(C)]
pub struct Job {
    /// IDLE (never used), HASHING, DONE or FAILED (Interlocked).
    pub state: AtomicI32,
    /// 1: the job looks for s<T>.xml.gz first.
    pub first_gz: Cell<i32>,
    /// 1: the file found is the raw XML.
    pub written_raw: Cell<i32>,
    /// 1: the job gzips the XML.
    pub gzip: Cell<i32>,
    /// The job's order among all jobs (the newest is the largest).
    pub seq: Cell<u32>,
    /// C's padding before the ticks (zero).
    pub pad: Cell<u32>,
    /// The save's tick.
    pub tick: Cell<u64>,
    /// The older save to delete (0 none).
    pub drop: Cell<u64>,
    /// The file's bytes.
    pub bytes: Cell<u64>,
    /// X4's save call's time, microseconds.
    pub save_us: Cell<u64>,
    /// The gzip's time, microseconds.
    pub gzip_us: Cell<u64>,
    /// The save folder, wide.
    pub folder: Cell<[u16; PATH_UNITS]>,
    /// "s<T>".
    pub name: Cell<[u8; NAME_BYTES]>,
    /// Why the job failed ("" none).
    pub why: Cell<[u8; WHY_BYTES]>,
    /// The file's SHA-256.
    pub sha: Cell<[u8; SHA_BYTES]>,
    /// The job's thread (None: none, or hashed on the step).
    pub thread: Cell<Option<Handle>>,
}
x4::cell_struct!(Job {
    state,
    first_gz,
    written_raw,
    gzip,
    seq,
    pad,
    tick,
    drop,
    bytes,
    save_us,
    gzip_us,
    folder,
    name,
    why,
    sha,
    thread
});

const _: () = assert!(size_of::<Arming>() == 664 && size_of::<Job>() == 720);

impl Job {
    /// An unused job (a static's zeros).
    pub const fn new() -> Job {
        Job {
            state: AtomicI32::new(IDLE),
            first_gz: Cell::new(0),
            written_raw: Cell::new(0),
            gzip: Cell::new(0),
            seq: Cell::new(0),
            pad: Cell::new(0),
            tick: Cell::new(0),
            drop: Cell::new(0),
            bytes: Cell::new(0),
            save_us: Cell::new(0),
            gzip_us: Cell::new(0),
            folder: Cell::new([0; PATH_UNITS]),
            name: Cell::new([0; NAME_BYTES]),
            why: Cell::new([0; WHY_BYTES]),
            sha: Cell::new([0; SHA_BYTES]),
            thread: Cell::new(None),
        }
    }
}
