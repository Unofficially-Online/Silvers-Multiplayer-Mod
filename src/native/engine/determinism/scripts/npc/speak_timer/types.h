/* Speak timer part: the sites, their bytes, the pinned blocks and the re-pointed calls' record (tests and
 * presentation/ui/speech_local.h use them). Included first by determinism/scripts/npc/speak_timer.h and by the
 * generated rust.h. */

#include "x4/ui/speech_language_layout.h"

/* The timer site in SpeakNextLine: the jne that sends a line with a sound handle to the audio's path. */
#define SPEAK_TIMER_SITE 0x5617cdu
#define SPEAK_TIMER_ORIGINAL 0x7275u /* jne rel8 +0x72 (little endian 75 72) */
#define SPEAK_TIMER_PATCHED 0x9090u
#define SPEAK_TIMER_STOP 139u /* docs/LOCKSTEP-REGISTRY.txt */
#define SPEAK_TIMER_BLOCK 0x561340u
#define SPEAK_TIMER_BLOCK_SIZE 0x6c6u
#define SPEAK_TIMER_BLOCK_SHA "8c135b9a88e8627b0735963bead8048abf0b530deff6c98621d04367a2a9d478"
/* The mute site in the same pinned block, presentation/ui/speech_local.h's (native_gate_speech_local):
 * whether a line's voice sound starts at all. Either value passes the block pin. */
#define SPEAK_MUTE_SITE 0x56163bu
#define SPEAK_MUTE_ORIGINAL 0x0774u /* je rel8 +7 (little endian 74 07) */
#define SPEAK_MUTE_PATCHED 0x9090u
/* The lipsync site: a body's lipsync length replaced the line's duration where each client presented the
 * body. The jnc becomes a jmp over that store; the animation still plays. */
#define SPEAK_LIPSYNC_SITE 0x37cb02u
#define SPEAK_LIPSYNC_ORIGINAL 0x0573u /* jnc rel8 +5 (little endian 73 05) */
#define SPEAK_LIPSYNC_PATCHED 0x05ebu  /* jmp rel8 +5 */
#define SPEAK_LIPSYNC_BLOCK X4_RVA_BODY_CLASS_START_LIPSYNC_ANIM_DURATION_BLOCK
#define SPEAK_LIPSYNC_BLOCK_SIZE 0x60u
#define SPEAK_LIPSYNC_BLOCK_SHA "210ae677d7628c25d8ad91011a638e0d3b5b7417c4c1363bee530d9a9acae520"

/* Calls of SpeakNextLine inside the pinned ranges that presentation/ui/speech_local.h re-points. While one
 * holds exactly its patched bytes, its range is hashed with the original call there. */
#define SPEAK_TIMER_SITES 4u
typedef struct {
    unsigned rva;
    unsigned char original[5], patched[5];
    int on;
} speak_timer_site_t;
