/* Portable state, part: the fixture records, limits and caller-owned writer. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ---- Frame layout ---- */

#define PORTABLE_ACTORS 12u
#define PORTABLE_FRAME_CAPACITY 4096u
#define PORTABLE_COVERAGE 31u

typedef struct {
    uint32_t transform[12]; /* local position xyz, followed by three basis xyz vectors */
    uint64_t refs[2];       /* saved component IDs for native ref_b0 and ref_b8 */
} portable_bank;
typedef struct {
    uint64_t saved, parent, hull;
    uint16_t fixture_slot;
    uint8_t present, kind, controller;
    uint32_t coverage;
    char macro[64], owner[64];
    portable_bank active, other;
} portable_actor;
typedef struct {
    unsigned char contract[32];
    uint64_t tick, game, calls, returns, receipt_tick;
    uint32_t commands[2];
    portable_actor actors[PORTABLE_ACTORS];
} portable_frame;

/* ---- Writer ---- */

typedef struct {
    unsigned char *data;
    size_t capacity, length;
    int failed;
} portable_writer;
