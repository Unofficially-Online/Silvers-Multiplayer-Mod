/* Pinned Anark calls and the per-object update clocks. The menu check uses ui_frames' pin. */
#define UHF_STOP_REASON 277u
#define UHF_SITE 0x138f477u
#define UHF_SCENE 0x1399c40u
#define UHF_SITE_BLOCK 0x138f460u
#define UHF_SITE_BLOCK_SIZE 0x20u
#define UHF_SITE_BLOCK_SHA "b9589809b617803bc9ecea5f1f7bf73017c0c26e605bf774baf33bdf503a220f"
#define UHF_SCENE_PIN 0x20u
#define UHF_SCENE_SHA "f1dab7026e2d9766968166e135e63c22eed0c04179c72b04c4a692f7a2fa9ce7"
#define UHF_ENGINES 0xaf8e50u
#define UHF_ENGINES_PIN 0x40u
#define UHF_ENGINES_SHA "27663ee78a1d1b131e66a1f93f147a2ef8039cd34beafab3e0e863634cccc7bb"
#define UHF_MANAGER_VT 0x2bc0dc0u
#define UHF_ENGINES_SLOT 3u
#define UHF_LUA_VT 0x2bc1048u
#define UHF_LIST 0x28u
#define UHF_COUNT 0x38u
#define UHF_LIST_MAX 64u
#define UHF_STUB_SIZE 0x1000u
#define UHF_BURST_US 1000u
#define UHF_OBJECTS 16u
typedef void (*uhf_scene_fn)(void *, void *, int);
typedef void (*uhf_manager_fn)(void *);
typedef unsigned char (*uhf_menu_fn)(void);
typedef void uhf_object;
typedef struct {
    unsigned hz, installed, restored;
    uint64_t interval_us;
    unsigned char *stub;
    const char *stage;
    volatile LONG64 failures;
    uint64_t scene_runs, scene_skips, engine_runs, engine_skips, engine_lua, no_menu, foreign, full;
    struct {
        const void *object;
        uint64_t last_end_us;
    } last[UHF_OBJECTS];
    uhf_menu_fn menu_shown;
} uhf_data;
static uhf_data *uhf_current(void) {
    static uhf_data state = {.stage = "off"};
    return &state;
}
#define uhf (*uhf_current())
