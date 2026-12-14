/* Build RNG, part: the domain, the site, the draw, the scheduler, the stop reason and the draw's type
 * (determinism/random/build_rng.h). Both builds include it: the C module and the Rust shell. */

#define BRNG_DOMAIN 0x58344c4255494c44ULL /* "X4LBUILD" */
/* call Random::FloatRange in the build storage's update scheduler */
#define BRNG_SITE X4_RVA_CONTAINER_SCHEDULE_BUILD_UPDATE_DRAW_CALL
#define BRNG_DRAW X4_RVA_RANDOM_FLOAT_RANGE /* Random::FloatRange(uint64_t *word, float range) */
#define BRNG_SCHEDULER 0x428800u
#define BRNG_STOP_REASON 152u /* 150 gravidar wide, 151 event RNG */
typedef float (*brng_draw_fn)(uint64_t *, float);
