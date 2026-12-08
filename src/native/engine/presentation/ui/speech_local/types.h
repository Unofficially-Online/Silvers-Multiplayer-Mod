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
#define SPL_KIND_CONV 2u /* noted at the apply of a player's conversation start: the person it talks to */
typedef unsigned char (*spl_option_fn)(void *, const char *, unsigned char);
typedef void *(*spl_speaker_fn)(void *, void **);
typedef void (*spl_next_fn)(void *);
typedef unsigned char (*spl_queue_fn)(void *, void *, int, unsigned char, void *, void *, unsigned, void *);
