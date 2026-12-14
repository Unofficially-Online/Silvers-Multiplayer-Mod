/* MD resume RNG, part: the module's keys, the call site's numbers and the records; it defines no variable and
 * no function. Included first by md_resume_rng.h. */

#define MD_RESUME_DOMAIN 0x58344c4d44524553ULL /* "X4LMDRES" */
/* The Linux gate (linux/gate_md_resume.h) defines these for its executable, and its own patch. */
#ifndef MD_RESUME_OWN_PLATFORM
#define MD_RESUME_CALLER 0x1115960u /* Cue_ResumeAfterLoad */
#define MD_RESUME_SITE 0x1115badu /* E8 -> MD_RESUME_DELAY */
#define MD_RESUME_DELAY 0x111f8c0u /* cue delay evaluator: (cue, slot) -> double seconds */
#define MD_RESUME_THUNK 4032u
#endif
#define MD_RESUME_TABLE 4096u
#define MD_RESUME_PROBES 128u
#define MD_RESUME_RING 1024u
typedef double (*md_resume_fn)(void *, uint64_t);
typedef struct {
    uint64_t tick, owner, slot, activation;
    uint32_t count, used;
} md_resume_slot_t;
typedef struct {
    uint64_t tick, owner, slot, activation, ordinal, key, natural, exit, delay;
    uint32_t draws;
    uint8_t unnamed, thread;
    char name[64];
} md_resume_row_t;
