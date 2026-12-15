/* Render foot, part: the state, the pins, the own slot and the mode in effect. */

/* ---- State ---- */

static int rfoot_mode, rfoot_armed, rfoot_pending, rfoot_pins_checked, rfoot_rows_on, rfoot_restored = 1;
static volatile LONG rfoot_active;
static volatile LONG64 rfoot_failures;
static volatile int rfoot_open;
static volatile DWORD rfoot_open_thread;
static const char *rfoot_stage = "off", *rfoot_why = "-";
static volatile LONG64 rfoot_ids[PILOT_SLOTS + 1]; /* each slot's figure (0: none), from the probe */
static rfoot_item rfoot_items[PILOT_SLOTS + 1];
static int rfoot_window;
static double rfoot_s;
static __declspec(align(64)) unsigned char rfoot_blocks[PILOT_SLOTS + 1][RDISP_BLOCK_BYTES];
static rdisp_swap rfoot_swaps[PILOT_SLOTS + 1];
static unsigned rfoot_swap_count;
static unsigned char rfoot_drawn[PILOT_SLOTS + 1]; /* moved in the call in flight */
static float rfoot_drawn_lift[PILOT_SLOTS + 1]; /* ...and the jump's lift drawn (m) */
static double rfoot_floor[PILOT_SLOTS +
                          1]; /* each slot's floor: its player's own height on the ground (FPC pose y) */
static unsigned char *rfoot_floor_room[PILOT_SLOTS + 1]; /* ...in this room (NULL: none yet) */
static rfoot_row *rfoot_ring;
static volatile LONG64 rfoot_row_seq;
static int64_t rfoot_t0;
static uint64_t rfoot_samples, rfoot_sampled, rfoot_dead, rfoot_not_npc, rfoot_no_block, rfoot_first,
        rfoot_moved, rfoot_still, rfoot_snaps, rfoot_reparented;
static uint64_t rfoot_frames, rfoot_swapped, rfoot_restores, rfoot_stale, rfoot_foreign, rfoot_nested,
        rfoot_rows_n, rfoot_anim_reads, rfoot_anim_fail;
static uint64_t rfoot_places, rfoot_place_other_room, rfoot_place_snaps, rfoot_followed, rfoot_place_across;
static uint64_t rfoot_floors, rfoot_airborne, rfoot_no_floor, rfoot_lift_wild, rfoot_lifted, rfoot_landings;
static int rfoot_own_ground = -1;
static uint64_t rfoot_own_ground_tick; /* this client's own player at the last walking sample */
static struct {
    double displacement, lift_max, carry_max;
    uint64_t carried;
    uint64_t part_fixed, part_tries, part_far;
    double part_max;
    int pivot;
    double pivot_time, turn_max;
    uint64_t pivot_frames, pivot_held;
} rfoot_heights = {.pivot_time = -1.0};
#define rfoot_pivot rfoot_heights.pivot
#define rfoot_tp rfoot_heights.pivot_time
#define rfoot_pivot_turn_max rfoot_heights.turn_max
#define rfoot_pivot_frames rfoot_heights.pivot_frames
#define rfoot_pivot_held rfoot_heights.pivot_held
#define rfoot_disp_max rfoot_heights.displacement
#define rfoot_lift_max rfoot_heights.lift_max
#define rfoot_carry_max rfoot_heights.carry_max
#define rfoot_carried rfoot_heights.carried
#define rfoot_part_fixed rfoot_heights.part_fixed
#define rfoot_part_tries rfoot_heights.part_tries
#define rfoot_part_far rfoot_heights.part_far
#define rfoot_part_max rfoot_heights.part_max

/* Query the actual pose relative to the moving node's parent. Keep the aligned buffer and SEH on
 * the engine side of the bridge. Both builds use the transport module's pinned relative transform. */
static unsigned char *rfoot_ride_player(unsigned slot) {
    return slot == 1 ? pslot_p1 : slot <= PILOT_SLOTS ? pslots[slot].player : NULL;
}
static int rfoot_ride_time(double *now) {
    return pftr_relative && pnat_fn.time && pnat_fn.time(now);
}
static int rfoot_ride_sample(unsigned char *player, double now, unsigned char *frame, float out[16]) {
    __attribute__((aligned(16))) float m[16] = {0};
    m[4] = m[9] = m[14] = 1.0f;
    ++rfoot_part_tries;
    __try {
        pftr_relative(player, m, now, frame, 0);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        return 0;
    }
    if (!rdisp_finite(m)) {
        return 0;
    }
    memcpy(out, m, sizeof(m));
    return 1;
}
static void rfoot_ride_local(const rdisp_xf *real, const rdisp_xf *inverse, rdisp_xf *out) {
    rdisp_compose(real, inverse, out);
}

/* ---- Pins, the failure, the own slot, the mode in effect ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} rfoot_pin_table[] = {
        {0x6bec90u, 0x40u,
         "81786975fb288cff97eaf4bdf0ea0795867bf0d5bf4e2d0d664c5c6a6c470e82"}, /* U::NPC's draw entry */
        {0x6bee87u, 0x7u,
         "1732964622081cdfe0e8815904d6508cc90600be4b03e700de49d07d384dc6af"}, /* ...its body: lea r14,[r15+0x4e0] */
        {0x380e44u, 0x57u,
         "a1078df3d0e738959ed702c7eab5c0a140e5f6435e99ae44ca6342354894cd60"}, /* BodyClass::Move: state, map, default */
        {0x381184u, 0x18u,
         "a912efbb857c60bf713d47ca47fe41bc159ac83504a58c4ba88e42700d2ca4b1"}, /* ...the motion handle +0x190 */
        {0x14bab90u, 0x80u,
         "4b6fe8b7ebdccfe95c09d599d4de163f457fc539783d2c6a60d27da7932e2cf4"}, /* GetAssetIntern: the table walk */
        {0x12a0060u, 0x6au,
         "d763c2c6c5e996ed764b3bfb6e2a9a95e80187e98a10c52352d392672778d0c6"}, /* the elapsed getter (vfunc 28) */
        {0x12a5420u, 0x150u,
         "c4a022ea842525bb7aaae81399594e1a54dee5f7523a6f37aac2107159c24814"}, /* ...its control lookup */
        {0xd80c54u, 0x2bu,
         "164cd826a94849b9001bbc22dcec9b464597ec23efa33849b017808991bf22ca"}, /* the FPC's update: ground state -> +0x220 */
        {0xd811b7u, 0x1au,
         "a97dfac6e270adb01091755f0cd5b986fe8a2b1d7b1f1cdc3ceac637fc6c589f"}}; /* ...its vertical speed -> +0x94 */

/* A slot's walking player's FirstPersonController (slot 1: X4's player's movement controller), NULL when it
 * has none. */
static unsigned char *rfoot_player_fpc(unsigned slot) {
    unsigned char *fpc = NULL;
    void *vt = NULL;
    if (slot != 1) {
        return pfslot_walking_fpc(slot);
    }
    return pslot_p1 && sample_read(pslot_p1 + RFOOT_MOVEMENT, &fpc, 8) && fpc && sample_read(fpc, &vt, 8) &&
                           vt == (void *)(X4P(RFOOT_FPC_VTABLE))
                   ? fpc
                   : NULL;
}
