/* Bullet cadence, part: the numbers and types tests and neighbours use (outside the Rust switch). */

#define BULLET_CADENCE_SITE 0xd50414u
#define BULLET_CADENCE_BLOCK 0xd503eau
#define BULLET_CADENCE_BLOCK_SIZE 0x95u
#define BULLET_CADENCE_ORIGINAL 0x3375u /* jne rel8 +0x33 (little endian 75 33) */
#define BULLET_CADENCE_PATCHED 0x33ebu  /* jmp rel8 +0x33 (eb 33) */
#define BULLET_CADENCE_BLOCK_SHA "6ecd9dafff6d0b4d5ac12e34aad61f4b6901ab66b9cc5ebfc1debf5c22f95d99"
#define BULLET_CADENCE_CUTSCENE 0x3d19900u /* cutscene manager; +0xb0 camera (preferred by 0x3e40a0) */
enum {
    BULLET_CADENCE_OFF,
    BULLET_CADENCE_EVERY,
    BULLET_CADENCE_OBSERVE
};
typedef struct {
    uint64_t moves, tested, same_frame, later;
} bullet_cadence_counts;
