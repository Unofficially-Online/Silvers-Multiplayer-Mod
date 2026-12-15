/* ---- Kinds and rows ---- */

#define BORD_ROWS 8192u
enum {
    BORD_AI_SAME,  /* a script's handler run at once inside another script's, both in one sector */
    BORD_AI_OTHER, /* the same in two sectors: a write across a border inside a step */
    BORD_AI_NONE,  /* the same, one of them in no sector */
    BORD_MD_AI,    /* MD inside a script's run */
    BORD_AI_MD,    /* a script inside MD's */
    BORD_MD_MD,    /* MD inside MD's */
    BORD_EV_SAME,  /* an event X4 delivers, its first object in the handler's sector */
    BORD_EV_OTHER, /* the same in another sector: a message across a border */
    BORD_EV_NONE,  /* the same with no object or no sector */
    BORD_EV_MD,    /* an MD cue's event */
    BORD_RUN,      /* a script's own timed run */
    BORD_KINDS
};
#define BORD_SECTOR_VT 0x2b1ea48u /* U::Sector's vtable */
/* One pair of the table: kind, event keyword and both scripts' names. */
typedef struct {
    uint64_t key, count, first;
    uint32_t keyword;
    uint8_t kind;
    char from[48], to[48];
} bord_row;
