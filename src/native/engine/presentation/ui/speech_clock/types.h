/* Speech clock, part: X4's clock, its lock and its four access sites (tests and session/join/join/admit.h use
 * them). It defines no function. Included first by presentation/ui/speech_clock.h. */

/* ---- X4's clock and its four access sites ---- */

#define SCLOCK_CLOCK 0x6b60e48u
#define SCLOCK_LOCK 0x6b60e10u
#define SCLOCK_VALUE 65536.0
#define SCLOCK_STOP 196u /* docs/LOCKSTEP-REGISTRY.txt */
#define SCLOCK_SITES 4u
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
#ifndef SCLOCK_OWN_PLATFORM
static const uint32_t sclock_site[SCLOCK_SITES]={0x561392u,0x5640d4u,0xfa3352u,0xfa335eu};
/* movsd xmm6,[rip+d] (reads) and movsd xmm0,[rip+d] / movsd [rip+d],xmm0 (the update), d naming SCLOCK_CLOCK. */
static const unsigned char sclock_code[SCLOCK_SITES][4]={{0xf2,0x0f,0x10,0x35},{0xf2,0x0f,0x10,0x35},{0xf2,0x0f,0x10,0x05},{0xf2,0x0f,0x11,0x05}};
#endif
// clang-format on
