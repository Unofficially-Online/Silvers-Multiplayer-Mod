/* Scope flags, part: the sites and test-visible state. */

static const struct {
    const char *name;
    unsigned rva, end, prefix;
    unsigned char bytes[8];
    unsigned pin;
    const char *sha;
} scf_hooks[SCF_HOOKS] = {
        /* mov [rsp+0x10],rdx (then mov [rsp+8],rcx): Camera 0x97dff0, CameraLeftEvent / CameraEnteredEvent */
        {"camera",
         0x97dff0u,
         0x97ee40u,
         5,
         {0x48, 0x89, 0x54, 0x24, 0x10},
         0x2bu,
         "6062cf6c43fb0d1d97c3d751976657d863b83ab9fa29b5492fd4cbe143fe60be"},
        /* mov rax,rsp; mov [rax+8],rbx: U::Component::BuildCache */
        {"cache",
         0x3d4a80u,
         0x3d517fu,
         7,
         {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08},
         0x6ffu,
         "c8bd534299f639285476f5738e8674a4e14dec04d8004b792eadfa11d92ec91c"},
        /* sub rsp,0x28; cmp byte [rcx+8],0 (the je behind them takes the flags): X4::GameRender::Move */
        {"render",
         0x121c1f0u,
         0x121c25au,
         8,
         {0x48, 0x83, 0xec, 0x28, 0x80, 0x79, 0x08, 0x00},
         106u,
         "5d20ad384ae9ce74bb15625b923fd33638ad20d3f9e553c5d9cb7d264b20ed6f"}};
static unsigned char *scf_page;
static unsigned char scf_patched[SCF_HOOKS][5];
static scf_fn scf_original[SCF_HOOKS];       /* the trampolines; tests put their own functions here */
static volatile LONG scf_any;                /* the entries are (being) written: the pins' view is on */
static volatile LONG scf_depth[SCF_HOOKS];   /* the frame thread's alone */
static volatile LONG64 scf_enters[SCF_HOOKS], scf_asked[SCF_QUERIES], scf_spared[SCF_QUERIES],
        scf_compared[SCF_QUERIES], scf_failures;
static int scf_installed, scf_restored, scf_mode, scf_intact;
static DWORD scf_ready;                      /* the frame thread whose counts are whole (0: none yet) */
static unsigned scf_busy, scf_top_tries;
static const char *scf_stage = "idle";
static struct {
    uint64_t tick;
    unsigned query, walk, flags;
} scf_last;
static USHORT (*scf_capture_test)(void **frames, unsigned capacity); /* tests: the stack at the UI's Move */

/* 'active': the cache question is also answered while a cache build runs on the frame thread, since its count
 * says the function is on the stack. scf_quick then answers 3 (yes, no walk) or 4 (yes, walk and compare). */
static int scf_active;
static volatile LONG64 scf_active_yes, scf_active_compared;
