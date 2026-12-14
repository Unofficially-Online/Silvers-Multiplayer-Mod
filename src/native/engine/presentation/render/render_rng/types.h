/* Render RNG, part: X4's code the module needs, the session domain, the step bound, the modes and the render
 * step's function type (the tests, pilot_present and the readers of the mode use them; both builds). */

#define RENDER_RNG_ENTRY 0x2c8ac10u        /* X4::GameRender vtable 0x2c8ac08 slot 1 */
#define RENDER_RNG_MOVE 0x121c1f0u
#define RENDER_RNG_CLIENT_ENTRY 0x2c8abe0u /* X4::GameClient render bank (framediet camera context) */
#define RENDER_RNG_CLIENT 0x122bfc0u
#define RENDER_RNG_CAMERA_ENTRY 0x2bae1b8u /* U::Camera slot 3 Render */
#define RENDER_RNG_CAMERA 0x983160u
#define RENDER_RNG_ID_MAP 0x6cf1500u
#define RENDER_RNG_DOMAIN 0x58344c52454e4452ULL /* "X4LRENDR" */
#define RENDER_RNG_STEP_BOUND 65536u
enum {
    RENDER_RNG_OFF,
    RENDER_RNG_SPLIT,
    RENDER_RNG_OBSERVE
};
typedef void (*render_rng_fn)(void *);
