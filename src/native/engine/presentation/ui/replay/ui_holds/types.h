/* UI holds, part: X4's hold function and its two UI call sites, our stub offsets, the module's types; it
 * defines no variable and no function. Included first by ui_holds.h. */

/* ---- X4 code: the hold function, its two UI callers, their call sites ---- */

#define UIH_KEEP 0x6e54c0u
#define UIH_KEEP_SIZE 0x142u
#define UIH_KEEP_SHA "5945adcf1a71df19845afecb5b40d9b0046dda6c2e505ab9d8d1d046eede0840"
#define UIH_ADD 0x8e8070u
#define UIH_ADD_SIZE 0x19cu
#define UIH_ADD_SHA "9158d38d408675e7c23b75c7bc9e71eb43f71553d1d7a2ce59dca218e08c7162"
#define UIH_DROP 0x8e8210u
#define UIH_DROP_SIZE 0x23du
#define UIH_DROP_SHA "0b492ddbbb23b0e0545c09d9cdb7904c836393ab47dd49dd8209f6b1aea91942"
#define UIH_SITE_ADD 0x8e81c9u
#define UIH_SITE_DROP 0x8e829bu
#define UIH_STUB_ADD 0xf00u /* on the slots' near page, far behind the others */
#define UIH_STUB_DROP 0xf20u
#define UIH_MAP 0x430u /* Universe: the UI's counted map of components (node +0x20 component, +0x28 count) */
#define UIH_NATIVE 256u
typedef uint64_t (*uih_keep_fn)(void *, unsigned char);
/* A hold X4 took natively: the component and how many times (an entry of uih_held). */
typedef struct {
    void *component;
    unsigned count;
} uih_held_t;
