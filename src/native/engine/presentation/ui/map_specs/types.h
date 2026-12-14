/* Map specs, part: the constants and types the module, its tests and map_fresh share. */

/* the entry hook */
#define MSPEC_FN 0x3d5180u
#define MSPEC_SIZE 0x2beu
#define MSPEC_SHA "17388f6d9addb32bb2d58a5e8bfd300095e3130a026538c3d99bcd7231d2698a"
#define MSPEC_STOP_REASON 255u
#define MSPEC_KIND_VIEW 8u /* the map behaviours' kind (and the HUD radar's, a RadarBehavior too) */
#define MSPEC_STUB 0x00u /* on this module's own near page */
#define MSPEC_TRAMPOLINE 0x40u
enum {
    MSPEC_OFF = 0,
    MSPEC_BLOCK = 1,
    MSPEC_OBSERVE = 2
};
typedef void (*mspec_fn)(void *, uint32_t, const uint32_t *, uint32_t, double);

/* what the map asked for */
#define MSPEC_MAP_FLAGS 9u /* the cached parent and the pose */
#define MSPEC_MAP_TRUNCATION 0x49u /* class 'object': nothing below an object */
#define MSPEC_CLASS_SECTOR 0x58u
#define MSPEC_CLASS_HIGHWAY 0x33u
#define MSPEC_WANTS 64u
typedef struct {
    uint64_t runtime, tick;
} mspec_want;
