//! X4 task fields and call sites. The ready-relative waiter and event offsets are shared by both tasks.
use x4::data::{app, game_client, image as executable, import, move_worker, x4_task, zone};
use x4::{Address, image};

/// TryEnterCriticalSection and the frame-start wait are the two required calls.
pub const SHARED: usize = 2;
/// Slots on the private page, in the order X4 sees them.
#[derive(Clone, Copy)]
pub enum Site {
    /// Zone::Move tries the traffic lock.
    Traffic,
    /// MoveWorker waits for the simulation start.
    Start,
    /// Shutdown waits for MoveWorker.
    Quit,
    /// MoveWorker releases the frame-end semaphore.
    Pose,
}

impl Site {
    /// The two indirect calls that both passes need.
    pub const REQUIRED: [Self; SHARED] = [Self::Traffic, Self::Start];

    /// Address of the call, before translating to the running image.
    pub const fn rva(self) -> u32 {
        match self {
            Self::Traffic => zone::proposed::site::MOVE_TRAFFIC_TRY_ENTER_CALL.rva,
            Self::Start => move_worker::proposed::site::FRAME_START_WAIT_CALL.rva,
            Self::Quit => game_client::proposed::site::SHUTDOWN_WAIT_CALL.rva,
            Self::Pose => move_worker::proposed::site::FRAME_END_RELEASE_CALL.rva,
        }
    }

    /// Import slot used by the unmodified indirect call.
    pub const fn import(self) -> u32 {
        match self {
            Self::Traffic => import::global::TRY_ENTER_CRITICAL_SECTION.rva,
            Self::Start | Self::Quit => import::global::WAIT_FOR_SINGLE_OBJECT.rva,
            Self::Pose => import::global::RELEASE_SEMAPHORE.rva,
        }
    }

    /// Each call points at a different function pointer on the same page.
    pub fn slot(self, page: Address) -> Address {
        page.offset(self as usize * size_of::<Address>())
    }
}

/// The 24-byte shutdown signature ends just before the displacement.
pub const fn quit_shape() -> u32 {
    Site::Quit.rva() - 22
}

/// The pose signature starts fourteen bytes before the release call.
pub const fn pose_shape() -> u32 {
    Site::Pose.rva() - 14
}

/// Return the waiter count relative to a pass's ready byte.
pub fn waiter(ready: Address) -> i32 {
    ready.offset(x4_task::proposed::WAITER).load_plain()
}

/// Fetch the done event only when a waiter exists.
pub fn done(ready: Address) -> Address {
    ready.offset(x4_task::proposed::DONE_EVENT).load_plain()
}

/// The application flag is guarded even while the world is being dismantled.
pub fn tearing_down() -> bool {
    image::read_global::<u32>(&app::global::STATE_FLAGS)
        .is_some_and(|flags| flags & app::proposed::STATE_TEARDOWN != 0)
}

/// Map a candidate address in the running image to a 9.00 RVA, including the image base itself.
pub fn rva(address: u64) -> u32 {
    if address < image::base() as u64 {
        return u32::MAX;
    }
    let offset = image::rva900_of(Address::new(address as usize));
    if offset < executable::rva::END as usize { offset as u32 } else { u32::MAX }
}

/// Only image code addresses count toward the six retained stack samples.
pub fn in_text(rva: u32) -> bool {
    use executable::proposed::{FIRST_SECTION_RVA, TEXT_END};
    (FIRST_SECTION_RVA..TEXT_END).contains(&rva)
}

/// Check the instructions and done-semaphore operand immediately preceding ReleaseSemaphore.
pub fn pose_displacement() -> Option<i32> {
    let now = image::address(pose_shape()).read::<[u8; 20]>()?;
    if now[..10] != [0x45, 0x33, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x48, 0x8b, 0x0d]
        || now[14..16] != [0xff, 0x15]
    {
        return None;
    }
    let sem = i32::from_le_bytes(now[10..14].try_into().ok()?);
    if image::rel(Site::Pose.rva(), sem) != move_worker::global::SEM_SIM_DONE.rva {
        return None;
    }
    Some(i32::from_le_bytes(now[16..].try_into().ok()?))
}
