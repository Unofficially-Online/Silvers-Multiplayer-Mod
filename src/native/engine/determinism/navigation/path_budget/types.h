/* Path budget, part: the X4 facts and limits the tests, gate.c and the Rust port share (included first by the
 * umbrella and by the Rust shell). */

/* ---- The site ---- */

#define PBUD_BLOCK 0xeaeda6u
#define PBUD_SIZE 0x56u
#define PBUD_NEXT X4_RVA_PATHING_MANAGER_UPDATE_BATCH_NEXT_AGENT
#define PBUD_CHEAP 0xeaedfeu
#define PBUD_SHA "3ae2bb137978a0e5817c2fd42abb8c2911841298ce23338f302e625c72042dc6"

/* ---- Limits ---- */

#define PBUD_STOP_REASON 176u /* 175 macro arena */
#define PBUD_MAX 100000u
