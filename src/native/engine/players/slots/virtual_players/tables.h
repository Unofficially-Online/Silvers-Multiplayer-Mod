/* Virtual players, part: X4's globals, the region table by class, the guard pages, the neighbours, the
 * handlers, the pins and the state. */

#define VPL_UNIVERSE 0x3d198f8u
#define VPL_PLAYER_NONE 0x3d196d8u
#define VPL_GAME 0x3d196f0u                 /* 9fc550's argument: +0x208 = the Universe pointer */
#define VPL_CONTROLLER_RVA 0x9fc550u
#define VPL_CONTROLLER_VTABLE 0x2c39488u
#define VPL_INPUT 0x6cf1560u
#define VPL_MAPPING 0x63e0u                 /* InputMapping multimaps in the input object (d898c0) */
#define VPL_REENTRY 0x38f4db4u
#define VPL_SLOTS_MAX 8u
#define VPL_IMAGE_SPAN 0x6fa9000u
enum {
    VPL_SIM = 1,
    VPL_DEVICE = 2,
    VPL_LOCAL = 3,
    VPL_OPTION = 4,
    VPL_SHARED = 5,
    VPL_CONFIG = 6,
    VPL_CLASSES = 7
};
enum {
    VPL_BASE_IMAGE = 0,
    VPL_BASE_PLAYER = 1
};
typedef struct {
    unsigned char base, cls;
    unsigned offset, size;
    const char *name;
    unsigned char pointer;
} vpl_region;
/* pointer = 1: the region is one component pointer (process address); hashes use its
 * portable identity (world identities), the swap moves the pointer itself. */
static const vpl_region vpl_regions[] = {
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b720, 0x30, "bank_device_rot",
         0},      /* mouse 720..728, key ramps 72c..734, analog 738..740 (d88a10), axes 744..74c */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b750, 0x20, "bank_rot_throttle",
         0}, /* processed yaw/pitch/roll 750..758, setpoint 75c, desired 760, smoothed 764, min/max 768/76c */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b770, 0x14, "bank_device_throttle",
         0}, /* axis last 770, 774, hold 778, ramp base 780 */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b784, 0x1, "bank_bound", 0}, /* d84c20 sets, d95180 consumes */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b785, 0x1, "bank_invert_throttle", 0}, /* state 0x5a */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b786, 0x1, "bank_match_speed",
         0}, /* d9cd00 / d97b50, read by vfunc33 */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b787, 0x1, "bank_steering_mode", 0},
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b788, 0xc, "bank_linear", 0}, /* processed x/y/z 788..790 */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b794, 0x3c, "bank_device_linear",
         0}, /* analog 794..79c, key ramps 7a0..7a8 */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b7d0, 0x10, "bank_stop_autopilot",
         0}, /* full stop 7d0/7d1, autopilot target 7d8 */
        {VPL_BASE_IMAGE, VPL_LOCAL, 0x2f4b7e0, 0x8, "bank_controls_share",
         0}, /* enabled 7e0, deactivation count 7e4 (menus, map) */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x2f4b7e8, 0x40, "bank_device_keys",
         0}, /* key flags 7e8..7fe, axis timers 800..820 */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b828, 0x1, "bank_flight_control", 0},
        {VPL_BASE_IMAGE, VPL_LOCAL, 0x2f4b829, 0x1, "bank_contexts",
         0}, /* PlayerController input contexts requested */
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b82a, 0x16e, "bank_controller_state",
         0}, /* highway brake 82a, 82c, vfunc33 state 830..994 */
        {VPL_BASE_IMAGE, VPL_OPTION, 0x2f4b9be, 0x2, "option_autoroll_stopship", 0},
        {VPL_BASE_IMAGE, VPL_OPTION, 0x2f4b9c0, 0x8, "option_aim_assist", 0},
        {VPL_BASE_IMAGE, VPL_OPTION, 0x2f4b9cc, 0x1, "option_collision_assist", 0},
        {VPL_BASE_IMAGE, VPL_SIM, 0x2f4b6d8, 0x1, "fire_at_cursor", 0}, /* 7e8ef0 */
        {VPL_BASE_IMAGE, VPL_SIM, 0x31be630, 0x54, "coefficients",
         0}, /* d924d0 writes 630..670, vfunc33 reads 67c/680 */
        {VPL_BASE_IMAGE, VPL_CONFIG, 0x31be6b8, 0x61, "coefficient_tables",
         0}, /* read by d94700 only, no writer; 0x31be718 a bool */
        {VPL_BASE_IMAGE, VPL_CONFIG, 0x31be720, 0x4c, "coefficient_tables_2",
         0}, /* 0x31be719..71b padding (vp-D1), 0x31be71c a neighbour (vp-G2) */
        {VPL_BASE_IMAGE, VPL_SIM, 0x31be770, 0xc, "bind_state", 0}, /* d84c20 / d8ca10 / d8ddb0 */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x31c1fd8, 0x8, "hold_timer", 0},
        {VPL_BASE_IMAGE, VPL_SIM, 0x38f0728, 0x4, "triggers", 0}, /* primary 728/729, secondary 72a/72b */
        {VPL_BASE_IMAGE, VPL_SHARED, 0x38f072c, 0x2, "fire_locks", 0}, /* MD input lock */
        {VPL_BASE_IMAGE, VPL_DEVICE, 0x38f4db5, 0x2, "steering_saved", 0}, /* d88710 mouse steering save */
        {VPL_BASE_IMAGE, VPL_SHARED, 0x38f4dc8, 0x8, "input_locks", 0}, /* MD input lock */
        {VPL_BASE_IMAGE, VPL_CONFIG, 0x3d19b10, 0x30, "flight_settings", 0}, /* 9e7dc0 at load */
        {VPL_BASE_IMAGE, VPL_SIM, 0x6b661d0, 0x18, "environment",
         0}, /* highway flags 6b661d0..d2, floats 6b661d4..e3 (d8dfe0) */
        {VPL_BASE_IMAGE, VPL_SIM, 0x6b661e8, 0x8, "environment_zone",
         1}, /* the zone pointer d95180 compares (8d2b80, d84730) */
        {VPL_BASE_PLAYER, VPL_SIM, 0x6aac, 0xc, "player_assist_activity",
         0}, /* assist 6aac, suspended 6aad, override 6aae, axis 6ab0, activity 6ab4 */
        {VPL_BASE_PLAYER, VPL_DEVICE, 0x6c00, 0x138, "player_camera_pick",
         0}, /* 717ed0 every frame from the camera: pick 6c00..6c10, aim 6c60..6c80, picked 6c88, last 6ce0..6d34 */
        {VPL_BASE_PLAYER, VPL_SIM, 0x6dd0, 0x8, "player_target",
         0}, /* soft target ID (9fcd70; match speed, shoot controller ctor) */
        {VPL_BASE_PLAYER, VPL_SIM, 0x6e20, 0x1, "player_shoot_flag", 0}};
#define VPL_REGION_COUNT (sizeof(vpl_regions) / sizeof(*vpl_regions))
#define VPL_BLOCK_MAX 0x600u
static const char *const vpl_class_names[VPL_CLASSES] = {"none",   "sim",    "device", "local",
                                                         "option", "shared", "config"};
/* Guard pages: every page holding a region. Undeclared bytes there that change
 * are reported (RVA ranges), never interpreted; the reentry flag counts as declared. */
#define VPL_GUARD_COUNT 7u
static const unsigned vpl_guard_pages[VPL_GUARD_COUNT] = {0x2f4b000, 0x31be000, 0x31c1000, 0x38f0000,
                                                          0x38f4000, 0x3d19000, 0x6b66000};
/* Neighbours: engine globals on the guard pages that belong to other subsystems
 * (live test A, vp-A1: they changed on both clients; readers/writers named from
 * the image). Not player state: masked out of the undeclared diff, their changes
 * counted per entry (passes in which any byte changed; VPLAYER_NEIGHBOURS). */
typedef struct {
    unsigned offset, size;
    const char *name;
} vpl_neighbour;
static const vpl_neighbour vpl_neighbours[] = {
        {0x2f4b6c8, 0x10, "zone_move"}, /* U::Zone::Move, 8419b0 */
        {0x2f4b6e8, 0x8, "fn_8d27f0"}, /* 8d2690 / 8d27f0 */
        {0x2f4b6f4, 0x4,
         "pathing_buffer_index"}, /* g_PathingStateBufferIndex2: frame double buffer, ~50 pathing/nav readers */
        {0x2f4b718, 0x8,
         "view_cache_index"}, /* g_ViewCacheWriteIndex(+Alt): UniverseFrameUpdate, PublishComponentViewCache */
        {0x2f4b99c, 0x4, "gravidar"}, /* AI::Gravidar::Run */
        {0x2f4bb18, 0x8, "particle_emitters"}, /* frkPEmitterEmit / frkPEmitterRestart */
        {0x31be71c, 0x4,
         "dword_31be71c"}, /* no RIP-relative reference in the image; vp-G2: set on one client after the controls returned */
        {0x31befd0, 0x8, "fn_fa7600"},
        {0x31c1fa0, 0x20,
         "production_trade"}, /* ProductionModule::ComputeEfficiency 1fa0, Player::AddTradeSubscription 1fb0, 6dd921 1fb8 */
        {0x38f06d8, 0x10, "fn_db3b0"},
        {0x38f0720, 0x4, "scene"}, /* Scene::vfunc915, 77b7de */
        {0x38f0ae8, 0x8, "game_load_save"}, /* GameClass NewGame / Load / Save, 6ea780 */
        {0x38f0bb8, 0x4008,
         "event_listener_stack"}}; /* g_EventDeliveryListenerStackDepth + 0x800 entries (99b450, 99c48e) */
#define VPL_NEIGHBOUR_COUNT (sizeof(vpl_neighbours) / sizeof(*vpl_neighbours))

/* InputMapping census: every registration is static except the dynamic ones
 * (AddonManager, CommAction, InfoAction, BasicScanAction, TeleportLuaAction). */
enum {
    VPL_H_UNKNOWN = 0,
    VPL_H_FLIGHT,
    VPL_H_PLAYER,
    VPL_H_WEAPON,
    VPL_H_HUD,
    VPL_H_WALK,
    VPL_H_CLIENT,
    VPL_H_UI,
    VPL_H_ADDON,
    VPL_H_KINDS
};
static const char *const vpl_handler_names[VPL_H_KINDS] = {"unknown", "flight", "player", "weapon", "hud",
                                                           "walk",    "client", "ui",     "addon"};
static const struct {
    unsigned rva;
    unsigned char kind;
} vpl_handlers[] = {{0xd86c80, VPL_H_FLIGHT},  {0xd870b0, VPL_H_FLIGHT},
                    {0xd87f70, VPL_H_FLIGHT}, /* d898c0: PlayerController flight */
                    {0x71bac0, VPL_H_PLAYER},  {0x71c640, VPL_H_PLAYER},
                    {0x71ca10, VPL_H_PLAYER}, /* 71b6c0: player entity */
                    {0x7e8ef0, VPL_H_WEAPON},  {0x7eb070, VPL_H_WEAPON},
                    {0x7e90b0, VPL_H_WEAPON},  {0x7eb160, VPL_H_WEAPON}, /* 9ed1f0: triggers */
                    {0xd7d3b0, VPL_H_WALK},    {0xd7d5c0, VPL_H_WALK},
                    {0xd7d690, VPL_H_WALK}, /* 9ed1f0: first person */
                    {0xaf1db0, VPL_H_HUD},     {0xaf3e70, VPL_H_HUD},
                    {0xaf3ee0, VPL_H_HUD}, /* af12b0: weapon groups, dialogs */
                    {0x122c070, VPL_H_CLIENT}, {0x122d740, VPL_H_CLIENT},
                    {0x122d970, VPL_H_CLIENT}, /* GameClient::Init: camera, options */
                    {0x3035a0, VPL_H_UI},      {0x303a50, VPL_H_UI},
                    {0x303cf0, VPL_H_UI}, /* 304f10: widgets */
                    {0x8c7a70, VPL_H_UI},      {0xe1c280, VPL_H_UI},
                    {0xe1c710, VPL_H_UI},      {0x10f2180, VPL_H_UI}, /* menus, map, cinematic */
                    {0x1177440, VPL_H_UI},     {0x8c5e10, VPL_H_UI},
                    {0xac2c60, VPL_H_UI}, /* dialog, HUD toggle, start */
                    {0xad1e00, VPL_H_ADDON},   {0xad1e70, VPL_H_ADDON}};
#define VPL_HANDLER_COUNT (sizeof(vpl_handlers) / sizeof(*vpl_handlers))
static unsigned vpl_handler_kind(uintptr_t handler, const unsigned char *base) {
    if (handler < (uintptr_t)base || X4RB(base, handler) >= VPL_IMAGE_SPAN) {
        return VPL_H_UNKNOWN;
    }
    unsigned rva = (unsigned)(X4RB(base, handler));
    for (unsigned i = 0; i < VPL_HANDLER_COUNT; i++) {
        if (vpl_handlers[i].rva == rva) {
            return vpl_handlers[i].kind;
        }
    }
    return VPL_H_UNKNOWN;
}
/* Whole-function pins (build 9.00): the getter called live, the layout evidence
 * of every region and of the multimap walk, and every static registration
 * function of the handler table (their lea displacements fix the handler RVAs). */
static const struct {
    unsigned rva, size;
    const char *sha;
} vpl_pin_table[] = {
        {0x9fc550, 277,
         "fca3a29a2c0ca40fafa27dac44da67e9b8bd0aa52b3d812c72b72f4ed212ca67"}, /* occupied controller */
        {0xd84c20, 1244,
         "be54c529ecbce01377450ef1c583fe747c80399bac1b226fd9d58ce41f973a17"}, /* bank reset 0x278 bytes */
        {0xd95180, 7221,
         "c55c35cea23632e2ab86e60c68f3222b7cab0160a788e662d67cde1309e63d33"}, /* PlayerController update */
        {0xd97e80, 3926, "2b297f805f6795a221c5c4ab139615e396380a46d000085902f41cca2aa50724"}, /* vfunc33 */
        {0xd924d0, 3221,
         "63cf643f55130eb8c05098e93155fd88b2d42a36a1cbba73c96ce6fd27343403"}, /* coefficients */
        {0xd8dfe0, 1022,
         "c860534e68204c9e8309d38549afbd3a00c6372f8c564d96ef88893497f57e9c"}, /* environment */
        {0xd8ddb0, 551,
         "f8db7671820371a5fc3094ce34b37ea0b073ee530d45019f3a62c3e1cb725a2b"}, /* throttle range bind */
        {0x7e8ef0, 448, "605405f7391c0afb49e071e63cedce457bc8e3ccf8076dde1d70b15fc9cc4a3c"}, /* triggers */
        {0x7e8bc0, 669,
         "5819f0a66ffd2d81124b022217b9eee0678448fb27024a8a49d8d4c149391351"}, /* shoot decision */
        {0x7e8650, 571,
         "14b9911767da0d3f65fa068c9c34dcd2d6b3aff872063498de4002fab8bb74fb"}, /* aim, player target */
        {0xd9bf70, 163,
         "b8c0b8b83decfbed296f7de7dc147d4d8e81e16a9ee811f4be000a88cd36b4c8"}, /* assist fields */
        {0x9fd120, 521,
         "3a686a762638a9d022d99bd44ab484ea5b225701adddf72b6cf40bf0d938df76"}, /* start activity */
        {0x710ed0, 1268,
         "9ec1a432995414451cee06a8e063412551a756680fb20e3e6a32097dfa90c4c9"}, /* activity writer */
        {0x1255cd0, 249,
         "dd68eff14ac7f102e961be6d0a2664b7919e333de8477cf6e83279e45199db5f"}, /* action dispatcher */
        {0x1255dd0, 259,
         "21c54fb4bc0b12b0da42f5ba984f0c6f952621748e3d9a2491671dd90c4d2c0b"}, /* state dispatcher */
        {0x1255ee0, 257,
         "aed9220ab8c1fd3b5ab649b587d579661a4f879e40b9e68f57877ac56c4c17c3"}, /* range dispatcher */
        {0xd898c0, 1115,
         "53766ee9ce21098b21408c31564e9f7269968034675e837994b3c6bf758f580c"}, /* flight registrations, input+0x63e0 */
        {0x71b6c0, 1023,
         "0e9acd0dbf23c0708ade6da15f9a05f5f3a9e37fdbac8cde7e8ec1c10eac6998"}, /* player entity registrations */
        {0x9ed1f0, 957,
         "ff9bfcb2989d3a16c2ca948a48f39cb212981efcfea323ebe109fab205bb5c85"}, /* weapon / first person registrations */
        {0xaf12b0, 1270,
         "8275feef85539718482ecc17c6a3cf81954c8e1f011e5f11d434e1f929997745"}, /* HUD registrations */
        {0x1223ce0, 11423,
         "694bb7ae85184641ef3e042b0be6ffa1388298f43535bbb2aede13ef524cd8e7"}, /* GameClient::Init registrations */
        {0x304f10, 1210,
         "d82e0e52c5d844e57608e0ca7fd3f966d3ac75a1b7121546d37764b5882604b5"}, /* widget registrations */
        {0x8d3090, 2027,
         "e15435220b4465d5dc5e761042f2117d72f68ca052c13c95527d598667ab31db"}, /* menu registrations */
        {0xe1c020, 599,
         "ac7e9bd1b966f76274fd393bffbcd74a50711f2a4c4c3066a5a87c4d9526e7b8"}, /* map registrations */
        {0x10ea140, 886,
         "9b39fc8641f8de54fc29873524d453db983f89b9df8cff42d68ab1ecb86f2eb3"}, /* cinematic registrations */
        {0x1177590, 662,
         "bac446e318003348144648b08872853860e83b71d0ff8bd95285d86d72a384d0"}, /* dialog registrations */
        {0x121c390, 1835,
         "57d3ea4b329aeb8f68cf0b069f632b5ba93ebbab781ed99be08ec85e0be071b9"}, /* GameClient ctor registrations */
        {0xac2aa0, 203,
         "db9bb1424ed84be849f4f6a00a9e324dee467a444173c6de3ba7bbd9ea4a6e24"}, /* start registration */
        {0xad5a10, 1546,
         "84817918dd0989286851722ad2657e3ae6d0dc0e214a276b272121ca69c0cb61"}}; /* AddonManager bindings */
#define VPL_PIN_COUNT (sizeof(vpl_pin_table) / sizeof(*vpl_pin_table))

typedef void *(*vpl_controller_fn)(void *);
typedef struct {
    unsigned char *base; /* image (production) or a test region */
    vpl_controller_fn controller; /* 9fc550 */
} vpl_env;
static vpl_env vpl_e;
static int vpl_armed, vpl_pins_checked, vpl_census_done;
static const char *vpl_stage = "off";
static uint64_t vpl_passes, vpl_missing, vpl_identity_changes, vpl_config_changes, vpl_reentry_seen,
        vpl_unbound, vpl_read_failures, vpl_last_tick;
static uint64_t vpl_class_changes[VPL_CLASSES], vpl_class_hash[VPL_CLASSES];
static uint64_t vpl_region_changes[VPL_REGION_COUNT], vpl_region_first[VPL_REGION_COUNT],
        vpl_region_last[VPL_REGION_COUNT];
static uint64_t vpl_changed_mask; /* regions that changed in the last pass */
static unsigned char vpl_now[VPL_BLOCK_MAX], vpl_prev[VPL_BLOCK_MAX];
static int vpl_have_prev;
static void *vpl_seen_player, *vpl_seen_controller, *vpl_seen_component;
static unsigned char vpl_guard_prev[VPL_GUARD_COUNT][4096], vpl_guard_declared[VPL_GUARD_COUNT][4096],
        vpl_guard_ever[VPL_GUARD_COUNT][4096 / 8];
static int vpl_guard_have;
static uint64_t vpl_undeclared_changes, vpl_neighbour_changes[VPL_NEIGHBOUR_COUNT];
static unsigned vpl_census[3][VPL_H_KINDS], vpl_census_nodes;
#define VPL_CENSUS_LIST 48u
static struct {
    unsigned char kind, cls;
    unsigned short id;
    unsigned rva;
} vpl_census_list[VPL_CENSUS_LIST];
static unsigned vpl_census_listed, vpl_census_dropped, vpl_census_failures;
