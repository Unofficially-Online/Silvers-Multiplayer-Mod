/* Move RNG, part: the thread-locals C neighbours read or tests write (character_play's near rule in
 * presentation/render, the join and character_play tests); they stay C's in both builds (the Rust module
 * reaches them by imports). Variables only. */

static __thread uint64_t bclk_npc; /* body clock rows (below): the NPC whose Move runs on this thread */
static __thread uint64_t bclk_alt; /* that body's runtime key (BCLK_RUNTIME_TAG); 0: none */
static __thread int bclk_inside;
static __thread void
        *bclk_self; /* presentation/render/character_play.h's near rule: that NPC (or player) object */
static __thread unsigned bclk_site; /* its kind: 0 an NPC, MRNG_PLAYER a player */
