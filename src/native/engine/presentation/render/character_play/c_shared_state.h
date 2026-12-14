/* Character play, part: the pins, the state and the near rule's asking body. */

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} cplay_pins[] = {
        {CPLAY_PLAY, 0xe4u, "ef572ffd5f74eb3c328d1c9ab4de373165a58ce7fa59c024250458d91fd6ddc2"}, /* slot 17 */
        {CPLAY_LOOKUP, 0x50u,
         "e014eab00533d7099da2cb730006f9ca889ee83f32726b5a21f322dd72a13197"}, /* slot 15 */
        {CPLAY_START, 0x268u,
         "90a7b94fe5ed0052f7b4a98239b1459aaeb2299a9b6964b0360cdc57e48ba84b"}, /* the play */
        {CPLAY_QUEUED, 0x1cbu,
         "cb4105d004949042030dc096830562f44b7beb4f2117fb68746aa6e2b02fd814"}, /* the play's queue */
        {0x14bab90u, 0x246u,
         "252b92d6ae56a121c5f2ff3c64296a212541a4b8e647bbbd41450e557a4e4e7d"}, /* GetAssetIntern */
        {0x14bb1d0u, 0x158u,
         "3d8ea0dfd151fa903d557af2356a2483deb04dd2d075de83f51c067733d201c4"}, /* the load queue */
        {0x14dc750u, 0x1d0u,
         "c955b702b116e56312397c65147b13ed9420c56507e809875b0ff523a643b479"}, /* XLib::AssetLoadThread's loop */
        {0x6bf470u, 0x40u,
         "97b8675ca90268f91a671d5de918f2d80709ad7c78922fe6812ffa5e78c3b5e1"}}; /* U::NPC slot 619 (the near rule) */

/* ---- State ---- */

/* The mode and the patches: the arming thread, the stop. */
static int cplay_installed, cplay_restored, cplay_mode;
/* native_gate_character_play_noload: 'sync' keys the words but loads nothing; one client's measurement. */
static int cplay_noload;
/* Failures, rows and calls off the MoveWorker: any thread, interlocked. Counters: the MoveWorker. */
static volatile LONG64 cplay_failures, cplay_rows, cplay_foreign;
static uint64_t cplay_calls, cplay_frame_calls, cplay_native, cplay_resident, cplay_absent, cplay_invalid,
        cplay_loads, cplay_unloaded, cplay_load_us, cplay_load_max_us, cplay_keyed, cplay_declined,
        cplay_draws, cplay_uncounted, cplay_overflow, cplay_tick = UINT64_MAX;
static struct {
    uint64_t character, motion;
    uint32_t count;
} cplay_pairs[CPLAY_PAIRS];
static unsigned cplay_pair_count;
static cplay_row cplay_ring[CPLAY_RING];
static const char *cplay_stage = "idle";

/* ---- The near rule: who is asking ---- */

/* The near rule: native_gate_character_near (a Move or a play) and _near_activation (an NPC's activation); 0
 * off. 'Near' is X4's own attention level of the asking body, the same on every client at every tick. Below
 * the rule's level a lookup answers none without asking X4 and a play is declined, on every client alike.
 * Counters per asker level: index 0 no body, 1..12 level 0..11. */
static int cplay_near, cplay_near_activation;
static uint64_t cplay_near_masked_lookups, cplay_near_masked_plays, cplay_level_absent[13],
        cplay_level_resident[13], cplay_scope_absent[VIEW_UI_SCOPES];
/* An NPC's activation (U::NPC vtable slot 619) builds its body, which asks the lookup for its character.
 * While the near rule is armed the entry notes the NPC as this thread's asking body for the call.
 * Data only: one vtable entry, by compare-and-swap. Off the simulation thread the original runs unnoted. */
static __thread void *cplay_activating;
static int cplay_activate_installed;
static uint64_t cplay_activations;
static cplay_activate_fn cplay_activate_override; /* tests only */
