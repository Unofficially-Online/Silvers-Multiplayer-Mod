/* Render shots, part: the state and the pins, the Move wrapper's notes, and X4's Find of a
 * live runtime ID (rshot_live, which other render modules use). */

/* ---- State ---- */

/* The mode and the checks: the main thread at arming and at the gate tick. */
static int rshot_mode, rshot_armed, rshot_pending, rshot_pins_checked, rshot_restored = 1;
static volatile LONG rshot_active;
static volatile LONG64 rshot_failures;
static volatile int rshot_open;
static volatile DWORD rshot_open_thread;
static const char *rshot_stage = "off", *rshot_why = "-";
/* The Move wrapper's notes (MoveWorker, slot 3). */
static unsigned char *rshot_notes[RSHOT_NOTES];
static unsigned rshot_note_count;
/* The step samples (MoveWorker, slot 10). */
static rshot_item rshot_items[2][RSHOT_ITEMS];
#ifndef X4MP_RUST_RENDER_SHOTS
static uint32_t rshot_hash[2][RSHOT_HASH];
#endif
static unsigned rshot_count[2], rshot_gen;
static int rshot_valid, rshot_window;
static uint64_t rshot_tick;
static double rshot_s;
/* Slot 10's swaps. */
static __declspec(align(64)) unsigned char rshot_blocks[RSHOT_ITEMS][RDISP_BLOCK_BYTES];
static rdisp_swap rshot_swaps[RSHOT_ITEMS];
static unsigned rshot_swap_count;
/* Accounting (MoveWorker; the status reads it unlocked). */
static uint64_t rshot_noted, rshot_notes_capped, rshot_samples, rshot_sample_skip, rshot_items_max,
        rshot_capped, rshot_dead, rshot_not_bullet;
static uint64_t rshot_elsewhere, rshot_no_block, rshot_first, rshot_moved, rshot_snaps, rshot_reparented,
        rshot_frames, rshot_swapped;
static uint64_t rshot_restores, rshot_stale, rshot_gone, rshot_clamped, rshot_own, rshot_probe,
        rshot_probe_refused, rshot_full, rshot_foreign, rshot_nested;
#ifndef X4MP_RUST_RENDER_SHOTS
static uint64_t rshot_sample_us, rshot_sample_us_sum, rshot_sample_us_max, rshot_apply_us, rshot_apply_us_sum,
        rshot_apply_us_max;
#endif
static double rshot_lead_last, rshot_lead_max, rshot_disp_max, rshot_bend_last, rshot_bend_max;
static uint64_t rshot_bent;
static int rshot_bend_rule = 1; /* native_gate_render_shots_bend */
static const struct {
    unsigned rva, size;
    const char *sha;
} rshot_pin_table[] = {
        {0xd4f090u, 0x1acu,
         "1690c279aeac79136f9234dd4f6144e59e653bb06a3c6dc101d3b4b67b397a5f"}, /* U::Bullet Move */
        {0xced70u, 0xb8u,
         "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36"}, /* ComponentRegistry::Find */
        {RSHOT_RENDER, 0x9deu,
         "f09e3b9aa5fb5ba4aaecd064b37a2bbfa6a56805eb110b715e8fb58706a803b2"}}; /* Positional render queue */

/* ---- Pins and the Move wrapper's notes ---- */

static void bullet_move(void *self);
