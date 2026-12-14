/* Scan mode, part: the pins, X4's numbers, the function table and the two sites' bytes the module and its
 * tests share. */

#define SCM_ACTIVITY 0x6ab4u
#define SCM_SCAN 3
#define SCM_KEY_CASE 0xd86d53u
#define SCM_KEY_CASE_SIZE 0x9cu
#define SCM_KEY_CASE_SHA "bfbd767706cc68915c6d19627f429f78522c2c4f051bac1c7418cfba7169f224"
#define SCM_TARGET 0x8a668u /* the scanned component, 0: no scan */
#define SCM_PROGRESS 0x8a678u /* float 0..1 */
#define SCM_LEVEL 0x8a67cu /* the level the finish discovers the target at */
#define SCM_GRACE 0x8a680u /* double: the time the scan is lost at while off target, -1 on target */
#define SCM_ALIVE 0xd1u /* component: in the world */
#define SCM_BLOCK 0x712c27u /* X4's per-frame progress, to 0x712f19 */
#define SCM_BLOCK_SIZE 0x2f2u
#define SCM_BLOCK_SHA "8414260d8ecf083d389b0a83a07efd12ade5af9c17864142f72885884c5b9e5f"
#define SCM_SKIP_TESTS 0x712c34u /* je 0x712c8c -> jmp: no abort tests */
#define SCM_SKIP_BODY 0x712c90u /* je 0x712f15 -> jmp: no progress, no finish */
#define SCM_CAN 0x734e50u
#define SCM_CAN_SIZE 0x1a5u
#define SCM_CAN_SHA "95ee1ae213c58b98a04e8ba2312d6b27093437a50f115ae06131592e3ce4dbf0"
#define SCM_ABORT 0x735330u
#define SCM_ABORT_SIZE 0x220u
#define SCM_ABORT_SHA "88e12c0e552ccbcd8acdc50bcbc457df113c54bb853742711569a8ca910c6694"
#define SCM_FINISH 0x735550u
#define SCM_FINISH_SIZE 0x32du
#define SCM_FINISH_SHA "72ca6825a7f910dcf7a0f24e00fb5d35fa560b4c2edfceaa8c71f24cf43c6e59"
#define SCM_GRACE_SECONDS 2.0 /* 0x2cbe920 */
#define SCM_RATE 0.5 /* 0x2cbe430: progress per second on target */
typedef struct {
    unsigned char (*can)(void *, void *, unsigned char);
    void (*abort)(void *);
    void (*finish)(void *, void *, int);
} scm_fns;
static const unsigned char scm_tests_was[2] = {0x74, 0x56}, scm_tests_off[2] = {0xeb, 0x56};
static const unsigned char scm_body_was[6] = {0x0f, 0x84, 0x7f, 0x02, 0x00, 0x00},
                           scm_body_off[6] = {0xe9, 0x80, 0x02, 0x00, 0x00, 0x90};
