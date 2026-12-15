/* Engine RNG, part: the domain, the site, the draw, the stop reason, the draw's type and the load's stream
 * (determinism/random/engine_rng.h). Both builds include it: the C module and the Rust shell; the Linux gate
 * (ERNG_OWN_PLATFORM) brings its own site, draw and type. */

#define ERNG_DOMAIN 0x454e47524546524eULL /* "ENGREFRN" */
#ifndef ERNG_OWN_PLATFORM
/* call Random::FloatRange in OnUpdateEngineParameters */
#define ERNG_SITE X4_RVA_NAVIGATION_CONTROLLER_UPDATE_ENGINE_PARAMETERS_DELAY_DRAW_CALL
#define ERNG_DRAW X4_RVA_RANDOM_FLOAT_RANGE /* Random::FloatRange(uint64_t *word, float range) */
#endif
#define ERNG_STOP_REASON 136u /* 135 is the shape order module's */
#ifndef ERNG_OWN_PLATFORM
typedef float (*erng_draw_fn)(uint64_t *, float);
#endif
/* the snapshot load's draws: (0, key, 2, 0, class); the fallback (0, 0, vtable, 3, none) */
#define ERNG_LOAD_STREAM 2u
#define ERNG_ATTACH_STREAM 4u /* initial refresh before the snapshot load */
#ifndef ERNG_OWN_PLATFORM
#include "x4/random/engine_attach_site.h"
#endif
