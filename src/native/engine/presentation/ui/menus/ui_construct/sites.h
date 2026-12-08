/* UI construct, part: every function this module calls or mirrors, as pinned; the state. */

/* ---- The pins ---- */

/* Every function this module calls or mirrors, and the layouts it reads. */
static const struct {
    unsigned rva, size;
    const char *sha;
} uicons_pin_table[] = {
        {0x1dc030u, 0x26b,
         "03becb1ab7bb6df4a86d09b5a46a0ca9cdd3a816ee2727887fe1a33100e81934"}, /* the stock commit, mirrored in uicons_commit */
        {UICONS_BUILD_TASK, 0x200, "381d0a719276870253cb9df24b411c9111dd99d4bb30634707c40e5d59cacca2"},
        {0xd57a50u, 0x200,
         "19da3c95d42dfb01ac2bde2ee31acc66d7f5b9da15c185dbe7382279d064d50f"}, /* the sequence copy: the source fields it reads */
        {0xd57880u, 0xd8,
         "8ceb30b115cfd1c365e91e59090aea8058910aac332d277df81e7c78f9921e18"}, /* the entry: layout, the ID counter and its lock */
        {0xd57fb0u, 0xcc,
         "c094fbbc5b436f360167d71bdf7b345bff013cbcd7202170116523b3c0023ba1"}, /* the entry count */
        {UICONS_UPGRADE_EMPTY, 0xb8, "19b19027479c7de3295f1939092fe4988968f93bf6a0e308b29471b011b17d3d"},
        {UICONS_UPGRADE_INIT, 0x138, "28fad574d19c1094cd57257d8fe8f797ca1d899bfd57d2d9c7da695e69e30341"},
        {UICONS_UPGRADE_FREE, 0xc6, "b7c21392072df6a2e7adea762f61be58461219f615b1991f977ae3dfe3b432c6"},
        {UICONS_UPGRADE_FROM, 0x1b7, "a5100f6a2ef1c0819fd7e2e7c817408d1d691f00d1206f6cb49207f2935ddaf0"},
        {UICONS_MACRO_LOOKUP, 0x200, "1429334fbb7608289771aab3cc39d865c4db0580738c170af0a96479beeccb0c"},
        {0x22c580u, 0xf2,
         "1f6f6f4eebb56450666e0ce60a132a8e8e07d4ccb4b9fec212c23aed5ad25913"}, /* AddMacroToConstructionMap: the database and the view */
        {UICONS_HOLOMAP_OF, 0x4f, "b5bdd5b4ec701d4a01390c16084468cbcbaaa46fe4b94a466e18bb198aae668a"},
        {UICONS_BUILD_CONTEXT, 0x7d, "fa9bc4d531cb476e99ec1d2629b43b2d42fe65c49e0e4827e396a49affd94783"},
        {UICONS_ALLOCATE, 0x40, "c4f2b09fc3f68e4e1d7c8b4e8abe7bfea677b0331eb1a26fb413a91abe45283d"},
        {UICONS_PLANNED_FN, 0x9b, "b360a0ecd9de255eb86ef29b024771f02dd28929ff893dbfff7538f397ce116f"},
        {0x1c8cc3u, 0x2ac,
         "6b5b8a07f8c29034628b079344094a394bea9732d6479fbf57bf3a13469cb333"}, /* GetBuildMapConstructionPlan2's entry reads */
        {0xe652cfu, 0xc6,
         "86238d333629cc9278632e34b46419fb6137c7ede15516415925a28ada6fc5ec"}, /* the plan import's connection lookup */
        {UICONS_LOADOUT, 0x194, "6f20d58e86193688adab765d3d6c105482f1843efcd40fe337f7e813a0743f00"},
        {UICONS_LOADOUT_COUNTS, 0x104, "a8456c606f100f4c96105106b5662b9343e361b272acc064f25ac0de123a2ab9"},
        {0x1c3ef0u, 0x149,
         "2c43f500796229d196896ffc979d1183e45ddb5c9910dd0589f673b599856ec9"}, /* CompareMapConstructionSequenceWithPlanned */
        {UICONS_OWNER_FN, 0x8,
         "7900022f876803a52ef0ebfca5f0f9ae79603c127b6ad4a32bc834758e27be53"}, /* GetTrueOwner: +0x348 (the station's owner check) */
};

/* ---- State ---- */

/* X4's functions: bound at arming on the UI thread. */
static uicons_fns uicons_fn;
/* The capture's loadout arrays, handed to X4's converter: the UI thread. */
static uicons_macro1 uicons_cap_macro[4][UIBUILD_ARRAY_MAX];
static uicons_group1 uicons_cap_group[2][UIBUILD_ARRAY_MAX];
static uibuild_ammo uicons_cap_ammo[2][UIBUILD_ARRAY_MAX];
static uibuild_software uicons_cap_software[UIBUILD_ARRAY_MAX];
/* The apply's decoded plan and the arena its strings and loadouts live in: the frame thread. */
static __attribute__((aligned(16))) unsigned char uicons_arena[0x10000];
static unsigned uicons_arena_used;
static uicons_plan uicons_rx_plan;
/* The source sequence the commit hands to X4, in X4's entry and vector layouts: the frame thread. */
static __attribute__((aligned(16))) unsigned char uicons_source[UICONS_ENTRIES_MAX][UICONS_ENTRY_SIZE];
static void *uicons_source_ptrs[UICONS_ENTRIES_MAX];
static uint64_t uicons_source_bookmarks[UICONS_ENTRIES_MAX];
static __attribute__((aligned(16))) unsigned char uicons_sequence[UICONS_SEQUENCE_SIZE];
/* The construction ID counter's window: the UI thread, at a UI move and the probe's frame. */
static int uicons_cid_on, uicons_cid_window;
static uint64_t uicons_cid_canon;
