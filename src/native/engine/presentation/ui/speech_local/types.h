/* Speech local, part: the constants and types of every part. */

/* ---- Constants and types ---- */

#define SPL_OPTION 0x1265960u /* (config, key, default) -> the option's value */
#define SPL_OPTION_HEAD 0x40u
#define SPL_OPTION_SHA "0f7ff3176475ae81a7d6a3cfe14ab108e22af757c411b56fb112d1de4667bb13"
#define SPL_OPTION_SITE 0x705bc0u /* U::Player 0x705b80: is speaktargetname on */
#define SPL_SPEAKER 0x703ac0u /* (player, &entity): the player's speaker among its children */
#define SPL_SPEAKER_SIZE 0x163u
#define SPL_SPEAKER_SHA "94108c4b1e32f39110a72c79323252d10ffe0ea9efe9d6de7c240d15d6648868"
#define SPL_NEXT 0x561330u /* U::EntitySpeakData::SpeakNextLine(this) */
#define SPL_NEXT_HEAD 0x40u
#define SPL_NEXT_SHA "248067cc4ba6d799712da8f0a67780d1fd4444e59be09d46362050cb3c79f61e"
#define SPL_OPTION_STUB 0x180u /* on the slots' near page, after the fade's (0x120, 0x140) */
#define SPL_NEXT_STUB 0x1a0u
/* U::EntitySpeakData's request to speak (lines, priority, interrupt, recipient, source, flags, text) */
#define SPL_QUEUE 0x561a10u
#define SPL_QUEUE_SIZE 0x8au
#define SPL_QUEUE_SHA "398d2e47b9907849f3d93468cf465aaa120e5bba4b57c7a55f5ac5c5df514900"
#define SPL_QUEUE_STUB 0x420u /* on the slots' near page, after the call monitor's (0x300..0x400) */
#define SPL_QUEUE_TRAMPOLINE 0x440u /* the request's first instruction, then on at +5 */
#define SPL_SPEAKERS 24u
#define SPL_KIND_READOUT 0u /* noted at the readout's option check */
#define SPL_KIND_CUE 1u /* noted at a request made in a player's own cue */
#define SPL_KIND_VOICE 3u /* presentation only, with no simulation owner */
#define SPL_KIND_CONV 2u /* noted at the apply of a player's conversation start: the person it talks to */
typedef unsigned char (*spl_option_fn)(void *, const char *, unsigned char);
typedef void *(*spl_speaker_fn)(void *, void **);
typedef void (*spl_next_fn)(void *);
typedef unsigned char (*spl_queue_fn)(void *, void *, int, unsigned char, void *, void *, unsigned, void *);
typedef struct {
    uint64_t id;
    unsigned owner, kind, voice;
} spl_speaker_entry; /* a speaker noted with its owner */

/* subtitles */
#define SPL_PICK 0x563bb0u
#define SPL_PICK_SIZE 0xb0u
#define SPL_PICK_SHA "3062f192868831cb6f66ff4da524710bf51c66cb8e5c1321b0c700c9771e0add"
#define SPL_PICK_BEGIN 0x2f57680u /* the set's first node */
#define SPL_PICK_END 0x2f57660u /* the set's end (its header) */
#define SPL_PICK_STUB 0xa80u /* on the slots' near page, after the undock events' (0xa40, 0xa60) */
#define SPL_STARTED 256u
static const unsigned char spl_pick_head[5] = {0x48, 0x8b, 0x05, 0xc9,
                                               0x3a}; /* mov rax,[rip+0x29f3ac9] (its first five bytes) */
/* the running build's bytes (x4/builds.h X4EXPECT; the macro names the array inside itself) */
#define spl_pick_head ((const unsigned char *)X4EXPECT(SPL_PICK, spl_pick_head, 5))
typedef struct {
    const void *data;
    int muted;
} spl_started_entry; /* a speak data's last start here: muted by us? */

/* rows */
#define SPL_ROWS 64u
#define SPL_CHAIN 6u
typedef struct {
    uint64_t tick, speaker, first, chosen, start, duration, offset;
    uint32_t line[2], chain[SPL_CHAIN];
    unsigned kind, count, owner, scope, muted, all, same, variant;
    int state[2], result;
    char cue[56];
} spl_row_entry;

/* the cut and the first walk */
#define SPL_CUT_SITE 0x562212u
#define SPL_CUT 0x562ba0u /* (speak data, priority): ends its line unless its priority (+0x58) is above */
#define SPL_CUT_SIZE 0x4eu
#define SPL_CUT_SHA "0f1debda638d6ef1c1d95d71e8d8984fde0f2f46a184d4deae95bf2199255333"
/* the walk's empty test and its acceptance of a node, through the in-order step */
#define SPL_CUT_WALK 0x562098u
#define SPL_CUT_WALK_SIZE 0x79u
#define SPL_CUT_WALK_SHA "afaede0a3a0dc9c98d52a7ce43aed4fad733b846192d880cafa72318388cc7f9"
#define SPL_CUT_NEXT 0x5621e6u /* the step's climb, the loop's end, and the call (X4's bytes at the site) */
#define SPL_CUT_NEXT_SIZE 0x31u
#define SPL_CUT_NEXT_SHA "7375360b9537aa148ea5e81ad3315ec0e511bbfa47edbd3dc4380167ecab3146"
#define SPL_CUT_STUB 0xaa0u /* on the slots' near page (free from 0xaa0 to 0xbff) */
typedef unsigned char (*spl_cut_fn)(void *, int);
#define SPL_FIRST_WALK 0x561fcdu
#define SPL_FIRST_WALK_SIZE 0x73u
#define SPL_FIRST_WALK_SHA "9377ac67e64743948fb533650cc4a162a548b1e2fc6ac4aa2160e2d7a7eaeab4"
#define SPL_FIRST_SITE 0x562028u /* cmp r10d,7 / je 0x562040: 41 83 fa 07 74 (one 16-byte block) */
#define SPL_FIRST_COMPARE 0x562032u /* X4's jl 0x561e87 after its cmp r11d,[r9+0x58] */
#define SPL_FIRST_NEXT 0x562040u /* the walk's in-order step */
#define SPL_FIRST_STUB 0x9c0u /* on the slots' near page (0x9a0..0xa3f free) */
#define SPL_FIRST_STUB_SIZE 0x60u

/* line ends and duration changes */
#define SPL_FINISH 0x562590u
#define SPL_FINISH_STUB 0xac0u /* on the slots' near page (free from 0xac0 to 0xbff after the cut's) */
#define SPL_FINISH_TRAMPOLINE 0xae0u
typedef void (*spl_finish_fn)(void *, unsigned char);
#define SPL_DURS 64u
typedef struct {
    const void *data;
    uint64_t start, duration;
} spl_dur_entry;
