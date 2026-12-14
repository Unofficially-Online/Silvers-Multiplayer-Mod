//! 9.00 facts from the release-line UI_HALF experiment. The gate maps these to the running image.
use x4::facts::Function;

/// The scene call and its containing basic block.
pub const CALL: u32 = 0x138f477;
/// Includes the conditional dirty-bit test and the entire call.
pub static BLOCK: Function = Function::new(
    0x138f460,
    0x20,
    c"b9589809b617803bc9ecea5f1f7bf73017c0c26e605bf774baf33bdf503a220f",
    c"gameface.scene_call",
);
/// Gameface scene update, taking scene, root and time.
pub static SCENE: Function = Function::new(
    0x1399c40,
    0x20,
    c"f1dab7026e2d9766968166e135e63c22eed0c04179c72b04c4a692f7a2fa9ce7",
    c"gameface.scene_update",
);
/// Script engine update. The pinned bytes include the list and count reads.
pub static ENGINES: Function = Function::new(
    0xaf8e50,
    0x40,
    c"27663ee78a1d1b131e66a1f93f147a2ef8039cd34beafab3e0e863634cccc7bb",
    c"anark_scene_manager.update_script_engines",
);
/// Scene manager vtable.
pub const MANAGER: u32 = 0x2bc0dc0;
/// UpdateScriptEngines is the fourth entry.
pub const SLOT: usize = 3 * 8;
/// Managers containing an Anark Lua engine are never throttled.
pub const LUA: u32 = 0x2bc1048;
/// Array of script engine pointers.
pub const LIST: usize = 0x28;
/// Number of entries in the array.
pub const COUNT: usize = 0x38;
