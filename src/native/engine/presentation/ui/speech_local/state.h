/* Speech local, part: the answer, the speakers, the line hooks' state. */

/* ---- Shared by the parts: the answer ---- */

/* Armed or not, the step's answer and the site's, owned MD frames, the status row's counters. */
static int spl_armed, spl_muted;
static int spl_site_muted, spl_lazy;
static uint64_t spl_frames, spl_toggles, spl_catchup, spl_far, spl_near, spl_unknown, spl_flips;
static unsigned spl_owner_depth; /* owned MD frames on the stack now */
static int spl_owner_before; /* the step's answer the outermost of them found */
static uint64_t spl_owner_frames, spl_owner_played, spl_owner_muted;
static const char *spl_stage = "idle";
static int join_catching_up(void);
static int (*spl_catching_up)(void) = join_catching_up; /* tests replace it */

/* ---- Shared by the parts: speakers, their owners and the line hooks ---- */

/* A speaker is noted with its owner: at the target readout's option check (the selecting player's computer),
 * at a request made in a player's own cue, at the apply of a player's conversation start. */
static const unsigned spl_next_sites[4] = {0x562575u, 0x5628cbu, 0x564108u, 0x9f07b4u};
static spl_option_fn spl_option_original;
static spl_speaker_fn spl_speaker_original;
static spl_next_fn spl_next_original; /* tests set their own */
static void *(*spl_player)(void); /* tests: the player the routine runs for */
static struct {
    uint64_t id;
    unsigned owner, kind;
} spl_speakers[SPL_SPEAKERS];
static void *spl_request_data; /* the request to speak X4 runs now (spl_queue, UI thread) */
static unsigned spl_request_owner;
static unsigned spl_speaker_next;
static int spl_lines_installed, spl_lines_tried;
static const unsigned char spl_queue_head[5] = {0x44, 0x88, 0x4c, 0x24, 0x20}; /* mov [rsp+0x20],r9b */
static unsigned char spl_queue_patched[5];
static int spl_queue_installed;
static spl_queue_fn spl_queue_original; /* tests: in place of the trampoline */
static unsigned char spl_option_patched[5], spl_next_patched[4][5];
static volatile LONG64 spl_lines_noted, spl_lines_played, spl_lines_muted, spl_cues_noted, spl_cues_cleared,
        spl_convs_noted;
static unsigned
mpp_show_slot(void); /* players/missions/mission_owners.h: the player whose own cue's frame runs now */
/* The player whose input X4's input feedback answers now (around its worker): its voice line is that
 * player's. */
static unsigned spl_input_owner;
/* Whose a request to speak is: the player whose own cue's frame runs, else the player whose input feedback
 * runs, else the player 2..N whose scope is open (in slot k's scope X4's player is player k). */
static unsigned spl_request_slot(void) {
    const unsigned cue = mpp_show_slot();
    if (cue) {
        return cue;
    }
    if (spl_input_owner) {
        return spl_input_owner;
    }
    return pstk_scope_slot >= 2 && pstk_scope_slot <= PILOT_SLOTS ? pstk_scope_slot : 0u;
}
static int ifb_install(void);
static void ifb_restore(void); /* presentation/ui/input_feedback.h */
