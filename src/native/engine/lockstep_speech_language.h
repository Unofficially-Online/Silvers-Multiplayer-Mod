/* A spoken line's length is the same on every PC, whatever language each player's X4 runs in (native_gate_speech_language,
 * a session default; needs native_gate_speak_timer, whose stop reason 139 and block pin it shares; Windows gate).
 *
 * The local state: the game's language. X4 takes it from Steam on each PC (docs/LAUNCHER.md), and nothing in a session holds
 * it: two friends whose Steam runs German and English play one session.
 *
 * What X4 does [F, X4.exe 9.00, read in the image]: U::EntitySpeakData::SpeakNextLine 0x561330 (rsi = the speak data from
 * 0x56135c on; +0x28 the line's text page, +0x2c its line) fetches the line's text from the text database [0x6cf1580] in THIS
 * PC's language (0x1262340), and at 0x5617b7 calls 0x1263650(database, &text, 0, 0.08): the text's UTF-8 code points times
 * 0.08 times the language's own factor (the table at [0x6cf1898], found by the database's language id). It stores that plus
 * 0.6 s as the line's duration +0x18. With the speak timer (lockstep_speak_timer.h) every line ends on exactly that duration,
 * and +0x18 also scales a line's relative speak timers (0x563d30). The end posts SpeakLineFinishedEvent / SpeakFinishedEvent
 * (OnSpeakFinished 0x562590): the next line of a dialogue, event_speak_finished cues, use cases and the speaker's busy
 * state. So with two languages every line ended at another step on each PC, and the MD instances and IDs made at the ends
 * parted (the speak timer's own note: "All clients need the same language").
 *
 * Here the call at 0x5617b7 goes to a stub on this module's near page (mov r9,rsi: the speak data as the fourth argument;
 * X4's fourth, the factor 0.08 in xmm3, is a constant, pinned) and on to slang_duration: while a session runs, the line's
 * page and line are looked up in a table of code point counts that the launcher makes on every PC from the game's own
 * ENGLISH text (t/0001-l044.xml of the base game and each Egosoft extension; src/lockstep/launcher/speechlengths.py,
 * written into the profile as x4ls-speech-lengths.bin): count x 0.08, the English factor 1. A line the table lacks (a
 * mod's own text) gets SLANG_MISS code points, also the same everywhere. Without a session X4's own answer (single
 * player keeps its language's timing). The voice and the subtitles stay in each player's language; only the moment the
 * simulation ends the line is the same. A table that fails to load arms with no entries (every line SLANG_MISS: the same
 * on every PC; status entries=0 shows it).
 *
 * Table file: "X4LSPL1\0", u32 count, u32 0, then count x {u32 page, u32 line, u32 code points}, strictly ascending by
 * (page, line); anything else is refused (entries=0, why=table). At most SLANG_MAX entries.
 *
 * Pins (refuse the arming): the site's call reaches 0x1263650; the bytes before it (mov [rsi+0x14],eax at 0x56179e: rsi is
 * the speak data; xor r8d,r8d; lea rdx,[rbp-0x20]; mov rcx,[rip+d]) and the factor's movsd xmm3,[rip+d] whose double is
 * 0.08. The site lies in the speak timer's pinned block: its block check takes the original call back in its copy while
 * the site holds exactly this module's call (speak_duration_site), and fails (stop 139, duration_site) once it holds
 * anything else. Status SPEECH_LANGUAGE installed= on= entries= hits= misses= x4= why=. */
#define SLANG_SITE 0x5617b7u              /* call 0x1263650 in SpeakNextLine */
#define SLANG_COUNT 0x1263650u            /* (database, &text, start, factor) -> code points x factor x the language's factor */
#define SLANG_SPEAK_PAGE 0x28u            /* speak data: the line's text page */
#define SLANG_SPEAK_LINE 0x2cu            /* ... and line */
#define SLANG_FACTOR_LOAD 0x5617a1u       /* movsd xmm3,[rip+d]: X4's factor */
#define SLANG_FACTOR 0.08
#define SLANG_MISS 40u                    /* code points of a line the table lacks (3.2 s) */
#define SLANG_MAX 2000000u
#define SLANG_STUB 0x00u                  /* on the module's page: mov r9,rsi; jmp slang_duration */
static const unsigned char slang_before[3]={0x89,0x46,0x14};                                   /* 0x56179e mov [rsi+0x14],eax */
static const unsigned char slang_args[10]={0x45,0x33,0xc0,0x48,0x8d,0x55,0xe0,0x48,0x8b,0x0d};   /* 0x5617a9.. */
static const unsigned char slang_factor_op[4]={0xf2,0x0f,0x10,0x1d};                            /* movsd xmm3,[rip+d] */
static const unsigned char slang_stub_head[3]={0x49,0x89,0xf1};                                 /* mov r9,rsi */
typedef double (*slang_count_fn)(void *database,void *text,size_t start,double factor);
typedef struct {uint32_t page,line,points;} slang_entry;
static slang_entry *slang_table;static uint32_t slang_entries;
static int slang_installed,slang_on;
static const char *slang_why="off";
static unsigned char *slang_page;
static unsigned char slang_original[5],slang_patched[5];
static volatile LONG64 slang_hits,slang_misses,slang_x4;
static slang_count_fn slang_count_test;   /* tests: X4's count */
/* The table from a file's bytes (the format above); 1 when taken. The old table is kept on a refusal. */
static int slang_take(const unsigned char *data,size_t size) {
    static const unsigned char magic[8]={'X','4','L','S','P','L','1',0};
    uint32_t count=0,zero=1;
    if(!data || size<16 || memcmp(data,magic,8)) return 0;
    memcpy(&count,data+8,4);memcpy(&zero,data+12,4);
    if(zero || count>SLANG_MAX || size!=16u+(size_t)count*12u) return 0;
    slang_entry *table=count?(slang_entry *)malloc((size_t)count*sizeof(slang_entry)):NULL;
    if(count && !table) return 0;
    for(uint32_t i=0;i<count;i++) {
        memcpy(&table[i],data+16+(size_t)i*12u,12);
        if(i && (table[i].page<table[i-1].page || (table[i].page==table[i-1].page && table[i].line<=table[i-1].line))) {free(table);return 0;}
    }
    free(slang_table);slang_table=table;slang_entries=count;return 1;
}
/* gate.speech_language(path): the table from the profile's file (UTF-8 path); 1 taken, 0 refused (no table then). */
static int slang_load(const char *path) {
    WCHAR wide[MAX_PATH];int ok=0;
    if(!path || !*path || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,MAX_PATH)) {slang_why="path";return 0;}
    HANDLE file=CreateFileW(wide,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) {slang_why="no_file";return 0;}
    LARGE_INTEGER size;
    if(GetFileSizeEx(file,&size) && size.QuadPart>=16 && size.QuadPart<=16+(LONGLONG)SLANG_MAX*12) {
        unsigned char *data=(unsigned char *)malloc((size_t)size.QuadPart);DWORD got=0;
        if(data && ReadFile(file,data,(DWORD)size.QuadPart,&got,NULL) && got==(DWORD)size.QuadPart) ok=slang_take(data,(size_t)got);
        free(data);
    }
    CloseHandle(file);
    slang_why=ok?"-":"table";return ok;
}
/* The line's code points in the table (binary search), or 0 when it has none. */
static int slang_find(uint32_t page,uint32_t line,uint32_t *points) {
    uint32_t lo=0,hi=slang_entries;
    while(lo<hi) {
        const uint32_t mid=lo+(hi-lo)/2;const slang_entry *e=&slang_table[mid];
        if(e->page==page && e->line==line) {*points=e->points;return 1;}
        if(e->page<page || (e->page==page && e->line<line)) lo=mid+1;else hi=mid;
    }
    return 0;
}
/* 0x5617b7 through the page: the line's length without its language while a session runs (the caller adds 0.6). */
static __attribute__((noinline)) double slang_duration(void *database,void *text,size_t start,const unsigned char *speak) {
    uint32_t page=0,line=0,points=SLANG_MISS;
    if(slang_on && stats.active && speak && read_local(speak+SLANG_SPEAK_PAGE,&page,4) && read_local(speak+SLANG_SPEAK_LINE,&line,4)) {
        if(slang_find(page,line,&points)) InterlockedIncrement64(&slang_hits);
        else {points=SLANG_MISS;InterlockedIncrement64(&slang_misses);}
        return (double)points*SLANG_FACTOR;
    }
    InterlockedIncrement64(&slang_x4);
    return (slang_count_test?slang_count_test:(slang_count_fn)(void *)X4P(SLANG_COUNT))(database,text,start,SLANG_FACTOR);
}
static int slang_pins(void) {
    if(!image || X4P(SLANG_SITE)[0]!=0xe8) return 0;
    int32_t rel=0;memcpy(&rel,X4P(SLANG_SITE)+1,4);
    if(X4REL(SLANG_SITE+5u,rel)!=SLANG_COUNT) return 0;
    if(memcmp(X4P(0x56179eu),slang_before,3) || memcmp(X4P(SLANG_FACTOR_LOAD+8u),slang_args,10)) return 0;
    if(memcmp(X4P(SLANG_FACTOR_LOAD),slang_factor_op,4)) return 0;
    memcpy(&rel,X4P(SLANG_FACTOR_LOAD)+4,4);
    double factor=0;   /* the constant on the running image (rip-relative: the load's end plus its displacement) */
    if(!read_local(X4P(SLANG_FACTOR_LOAD)+8+rel,&factor,8) || factor!=SLANG_FACTOR) return 0;
    return ((SLANG_SITE+4u)&~15u)==(SLANG_SITE&~15u);   /* one 16-byte block: one exchange */
}
static unsigned char *slang_alloc_page(void) {
    uintptr_t at=(uintptr_t)(X4P(SLANG_SITE))&~(uintptr_t)65535;
    for(uintptr_t distance=65536;distance<0x70000000;distance+=65536)
        for(int sign=-1;sign<=1;sign+=2) {
            uintptr_t candidate=sign<0?at-distance:at+distance;
            unsigned char *p=VirtualAlloc((void*)candidate,0x1000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
            if(!p) continue;
            intptr_t d=(intptr_t)p-(intptr_t)(X4P(SLANG_SITE));
            if(d>INT32_MIN/2 && d<INT32_MAX/2) return p;
            VirtualFree(p,0,MEM_RELEASE);
        }
    return NULL;
}
/* gate.speech_language(path): load the table (a missing or bad file: no entries) and arm. Before the first tick, after the
 * speak timer (its block pin must hold), on the frame thread. 1 armed. */
static int slang_arm(const char *path) {
    if(!slang_load(path)) {free(slang_table);slang_table=NULL;slang_entries=0;}   /* every line SLANG_MISS: still the same everywhere */
    const char *loaded=slang_why;
    if(slang_installed) {slang_on=1;return 1;}
    if(stats.issued || !speak_timer_installed) {slang_why=stats.issued?"late":"speak_timer";return 0;}
    if(!slang_pins()) {slang_why="pins";return 0;}
    if(!slang_page && !(slang_page=slang_alloc_page())) {slang_why="page";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(slang_page,0x1000,PAGE_READWRITE,&old)) {slang_why="page";return 0;}
    memset(slang_page,0xcc,0x1000);
    memcpy(slang_page+SLANG_STUB,slang_stub_head,3);
    {const void *target=(const void *)slang_duration;unsigned char *p=slang_page+SLANG_STUB+3;
     p[0]=0x48;p[1]=0xb8;memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;}   /* mov rax,imm64; jmp rax */
    if(!VirtualProtect(slang_page,0x1000,PAGE_EXECUTE_READ,&ignored)) {slang_why="page";return 0;}
    FlushInstructionCache(GetCurrentProcess(),slang_page,0x1000);
    memcpy(slang_original,X4P(SLANG_SITE),5);
    const int32_t rel=(int32_t)((intptr_t)(slang_page+SLANG_STUB)-(intptr_t)(X4P(SLANG_SITE)+5));
    slang_patched[0]=0xe8;memcpy(slang_patched+1,&rel,4);
    memcpy(speak_duration_site.original,slang_original,5);memcpy(speak_duration_site.patched,slang_patched,5);
    speak_duration_site.on=1;   /* before the write: the block check takes our call for the original from now on */
    slang_hits=slang_misses=slang_x4=0;slang_on=1;
    if(!view_cas_bytes(SLANG_SITE,slang_original,slang_patched,5)) {speak_duration_site.on=0;slang_on=0;slang_why="site";return 0;}
    slang_installed=1;slang_why=loaded;return 1;
}
static void slang_restore(void) {
    if(slang_installed && view_cas_bytes(SLANG_SITE,slang_patched,slang_original,5)) {slang_installed=0;speak_duration_site.on=0;}
    slang_on=0;
}
static int slang_status(char *out,size_t capacity) {
    const int n=snprintf(out,capacity,"installed=%d on=%d entries=%u hits=%lld misses=%lld x4=%lld why=%s",slang_installed,slang_on,
        slang_entries,(long long)slang_hits,(long long)slang_misses,(long long)slang_x4,slang_why);
    return n>0 && (size_t)n<capacity?n:0;
}
