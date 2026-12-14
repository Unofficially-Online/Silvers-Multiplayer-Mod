/* Pilot early, part: the ledger's rows (C in both builds). */

#define PEARLY_ROWS 64u
typedef struct {
    uint64_t tick;
    uint32_t hash;
} pearly_row;
