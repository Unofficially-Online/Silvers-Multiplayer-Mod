/* Player movement and the local camera. Checked on both supported images. */
#define HOWN_UNIVERSE_PLAYER 0x230u
#define HOWN_CALL 0xe8
#define HOWN_NOP_PREFIX 0x66
#define HOWN_NOP 0x90
#define HOWN_JUDGE 0x71301fu /* Player::Move: the camera's check, up to the call after the reset */
#define HOWN_JUDGE_SIZE 0x7au
#define HOWN_JUDGE_SHA "2262656a95ac6e03d4e0d13f481e7e451ffa0fc1b2a58526a03fc2474a25379a"
#define HOWN_JUDGE_SITE 0x713085u /* mov r8b,1; movzx edx,r8b; then call 0x9f9fe0 at 0x71308c */
#define HOWN_JUDGE_SITE_SIZE 7u
#define HOWN_JUDGE_CALL 0x71308cu
#define HOWN_JUDGE_RESET 0x9f9fe0u /* the cockpit view's setter */
/* mov rcx,r15: past the reset's call, X4's own no-reset target (jne at 0x713075, 0x713083) */
#define HOWN_JUDGE_AFTER 0x713091u
/* The call returns at SITE + 5. A foreign Move skips the padding and the entire reset call. */
#define HOWN_JUDGE_RESUME_SKIP (HOWN_JUDGE_AFTER - (HOWN_JUDGE_SITE + 5u))
#define HOWN_JUDGE_STUB 0x60u
#define HOWN_JUDGE_STUB_SIZE 47u
/* Player::Move: mov rbx,[r15+0x70]; test rbx,rbx; je 0x7114b5 (the blur's block) */
#define HOWN_BLUR_SITE 0x71148au
#define HOWN_BLUR_SITE_SIZE 5u /* the call written: the mov and the test's first byte */
#define HOWN_BLUR_RESUME_SKIP 2u /* the stub's return goes past the test's last two bytes, to the je */
#define HOWN_BLUR_PAST 0x71178fu /* the block's end: movaps xmm6,xmm9 (the pause's jump target, 0x711484) */
#define HOWN_BLUR_GLOBAL 0x6adfb74u /* float: the render's speed motion blur */
#define HOWN_BLUR_STUB 0xa0u
#define HOWN_BLUR_STUB_SIZE 64u
