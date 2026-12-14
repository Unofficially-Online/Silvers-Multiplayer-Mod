/* Radar walk, kept C part (both builds; RESHAPE CORE-REQUESTS "radar_walk"): the call site's bytes and the
 * own page that jumps to rwalk_entry. The three addresses inside X4's walk that its pin checks. */

static const unsigned rwalk_masks[3] = {0x3c, 0x48, 0xc9};

/* The site and its stage: UI thread (arm, restore) and the gate tick (check). */
static unsigned char *rwalk_page;
static unsigned char rwalk_original[5], rwalk_patched[5];
/* Interlocked: arm and restore write it (the gate's copy helpers read it). */
static volatile LONG rwalk_any;
