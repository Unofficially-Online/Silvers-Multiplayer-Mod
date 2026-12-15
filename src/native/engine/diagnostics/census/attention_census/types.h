/* ---- Tables ---- */

#define ACEN_REGISTRY 0x6cf1500u   /* the component registry's map */
#define ACEN_BLOCKS 0x58u          /* its 32 block pointers */
#define ACEN_SECTOR_VT 0x2b1ea48u  /* U::Sector's vtable */
#define ACEN_LEVELS 12u            /* attention levels 0..11 */
#define ACEN_CLASSES 2048u   /* powers of two */
#define ACEN_SECTORS 1024u
#define ACEN_PAIRS 16384u
#define ACEN_PAIR_FIRST 5u   /* pairs count the levels from here up */
#define ACEN_PAIR_LEVELS (ACEN_LEVELS - ACEN_PAIR_FIRST)
#define ACEN_CACHE 8192u     /* parents whose sector is known */
typedef struct {
    uintptr_t vtable;
    uint32_t levels[ACEN_LEVELS];
} acen_class;
typedef struct {
    const unsigned char *sector;
    uint64_t runtime;
    uint32_t levels[ACEN_LEVELS];
    int used;
} acen_sector;
typedef struct {
    uint32_t sector;
    uintptr_t vtable;
    uint32_t levels[ACEN_PAIR_LEVELS];
} acen_pair;
