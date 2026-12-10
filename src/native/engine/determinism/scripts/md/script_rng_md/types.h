/* Script RNG MD checks, part: the check, the thunk slot and the three call sites with their sources. */

/* The Linux gate (linux/gate_script_rng.h) defines its own check, thunk and sites. */
#ifndef SCRIPT_RNG_OWN_PLATFORM
#define MD_TIMED_CHECK X4_RVA_CUE_CHECK_CONDITIONS /* MD::Cue_CheckConditions(cue), no result */
#define MD_TIMED_THUNK 2016u      /* our thunk slot */
#endif
#define MD_TIMED_SITES 3u
#ifndef SCRIPT_RNG_OWN_PLATFORM
/* The calls in MDScheduler_Update (timed), Cue_EnterWaiting and Cue_RaiseCueEvent (listeners). */
static const uint32_t md_timed_site[MD_TIMED_SITES] = {X4_RVA_MD_SCHEDULER_UPDATE_CHECK_CONDITIONS_CALL,
                                                       X4_RVA_CUE_ENTER_WAITING_CHECK_CONDITIONS_CALL,
                                                       X4_RVA_CUE_RAISE_CUE_EVENT_CHECK_CONDITIONS_CALL};
#endif
static const unsigned md_timed_source[MD_TIMED_SITES] = {SR_TIMED, SR_WAIT, SR_RAISE};
