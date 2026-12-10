/* lockstep_step_watch.h: synthetic. Two threads blocked in a wait stand for X4's main and UI threads; the test polls the
 * watch itself (swatch_poll) with the main thread's stretch set back in time, then arms the real watch thread. */
static HANDLE test_swatch_release;
static DWORD WINAPI test_swatch_blocked(LPVOID unused) {(void)unused;WaitForSingleObject(test_swatch_release,INFINITE);return 0;}
static int test_swatch_seen_since;static LONG test_swatch_seen_where;
static void test_swatch_original(void *frame,unsigned char loading) {
    (void)frame;test_swatch_seen_since=InterlockedCompareExchange64(&swatch_since,0,0)!=0 && loading==1;
    test_swatch_seen_where=InterlockedCompareExchange(&swatch_where,0,0);
}
static void test_swatch_read(const char *path,char *out,size_t capacity) {
    FILE *f=fopen(path,"rb");size_t got=f?fread(out,1,capacity-1,f):0;if(f) fclose(f);out[got]=0;
}
static unsigned test_swatch_count(const char *text,const char *what) {
    unsigned n=0;for(const char *c=text;(c=strstr(c,what));c++) ++n;return n;
}
/* The threshold here: far above any stall of a busy PC, so a poll that must not sample cannot be late enough to. Twice
 * the threshold is reached by halving it. */
#define TEST_SWATCH_MS 60000u
/* The stretch began ms ago. */
static void test_swatch_back(unsigned ms) {
    LARGE_INTEGER now,f;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&f);
    InterlockedExchange(&swatch_where,SWATCH_FRAME);InterlockedExchange(&swatch_loading,0);InterlockedExchange64(&swatch_since,now.QuadPart-(LONGLONG)ms*f.QuadPart/1000);
}
static void test_swatch_reset(void) {
    swatch_open=0;swatch_open_samples=0;swatch_have_base=0;swatch_was_active=0;
    swatch_hangs=swatch_logged=swatch_lines=swatch_longest_ms=swatch_samples=swatch_failed=swatch_faults=swatch_polls=0;
    InterlockedExchange64(&swatch_since,0);
}
static void test_step_watch(void) {
    char dir[MAX_PATH],note[MAX_PATH];static char text[65536];DWORD got=GetTempPathA(MAX_PATH,dir);assert(got && got<MAX_PATH-40);
    snprintf(note,sizeof(note),"%sx4lan-stepwatch-test-%lu.txt",dir,(unsigned long)GetCurrentProcessId());DeleteFileA(note);
    WCHAR saved_paths[2][MAX_PATH];memcpy(saved_paths,crash_note_path,sizeof(saved_paths));
    assert(MultiByteToWideChar(CP_UTF8,0,note,-1,crash_note_path[0],MAX_PATH));crash_note_path[1][0]=0;
    const uint64_t saved_issued=stats.issued;const uint32_t saved_active=stats.active;const DWORD saved_main=main_thread,saved_ui=ui_thread;
    const int saved_boot=boot_mode,saved_phase=boot_phase;
    test_swatch_release=CreateEventW(NULL,TRUE,FALSE,NULL);assert(test_swatch_release);
    DWORD main_id=0,ui_id=0;
    HANDLE main_h=CreateThread(NULL,0,test_swatch_blocked,NULL,0,&main_id),ui_h=CreateThread(NULL,0,test_swatch_blocked,NULL,0,&ui_id);
    assert(main_h && ui_h);Sleep(50);
    HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    swatch_memory=(swatch_memory_fn)(void *)GetProcAddress(kernel,"K32GetProcessMemoryInfo");
    swatch_query=(swatch_query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationThread");
    assert(swatch_memory && swatch_query);
    test_swatch_reset();swatch_threshold_ms=TEST_SWATCH_MS;
    main_thread=main_id;ui_thread=ui_id;boot_mode=0;boot_phase=3;stats.issued=8161;
    /* The marks: X4's frame has the main thread while the original runs, the gate has it again after. */
    test_swatch_seen_since=0;gate_original_once(test_swatch_original,NULL,1);
    assert(test_swatch_seen_since && test_swatch_seen_where==SWATCH_FRAME && InterlockedCompareExchange64(&swatch_since,0,0) &&
           InterlockedCompareExchange(&swatch_where,0,0)==SWATCH_GATE);
    swatch_wait();assert(!InterlockedCompareExchange64(&swatch_since,0,0));swatch_waited();
    assert(InterlockedCompareExchange64(&swatch_since,0,0) && InterlockedCompareExchange(&swatch_where,0,0)==SWATCH_GATE && swatch_loading==1);
    /* Gate not active (or before the first step, or a joiner's boot): nothing, however long X4 holds the thread. */
    stats.active=0;test_swatch_back(2*TEST_SWATCH_MS);swatch_poll();assert(!swatch_open && !swatch_hangs);
    stats.active=1;stats.issued=0;swatch_poll();assert(!swatch_open && !swatch_hangs);
    stats.issued=8161;boot_mode=1;boot_phase=1;swatch_poll();assert(!swatch_open && !swatch_hangs);
    boot_mode=0;boot_phase=3;
    /* The gate's own code (its relay wait) is never a hang; a young stretch is none either. Both take the base. */
    InterlockedExchange64(&swatch_since,0);swatch_poll();assert(!swatch_open && swatch_have_base && swatch_module_count>2);
    test_swatch_back(10);swatch_poll();assert(!swatch_open && !swatch_hangs);
    /* A stretch of the threshold: STEP_HANG sample 1 with both stacks, the figures and the wall clock. */
    test_swatch_back(TEST_SWATCH_MS+20);swatch_poll();
    assert(swatch_open && swatch_hangs==1 && swatch_logged==1 && swatch_lines==1 && swatch_open_samples==1 && swatch_samples==2);
    test_swatch_read(note,text,sizeof(text));
    assert(test_swatch_count(text,"[X4LAN] NATIVE_GATE STEP_HANG tick=8161 ms=")==1 && strstr(text," sample=1 at=20") && strstr(text,"Z where=frame loading=0 teardown=0 held=0 "));
    assert(strstr(text," ws_mb=") && strstr(text," faults=+") && strstr(text," avail_mb=") && strstr(text," io_read_kb=+") && strstr(text," io_ops=+") &&
           strstr(text," cpu_ms=+") && strstr(text," main_cpu_ms=+") && strstr(text," frame_cpu_ms=+") && strstr(text," base_ms=") && strstr(text,"\r\n"));
    {   /* each stack: several frames, the wait inside ntdll */
        const char *m=strstr(text," main="),*f=strstr(text," frame=");assert(m && f && m<f);
        char main_part[2048];size_t len=(size_t)(f-m);assert(len<sizeof(main_part));memcpy(main_part,m,len);main_part[len]=0;
        assert(strstr(main_part,"ntdll.dll+") && strchr(main_part,'>') && !strstr(main_part,"fault"));
        assert(strstr(f,"ntdll.dll+") && strchr(f,'>'));
    }
    /* No second sample before twice the threshold; at it, sample 2 (the same stretch: its start is unchanged). */
    swatch_poll();assert(swatch_open_samples==1 && swatch_lines==1);
    swatch_threshold_ms=TEST_SWATCH_MS/2;swatch_poll();assert(swatch_open_samples==2 && swatch_lines==2);swatch_threshold_ms=TEST_SWATCH_MS;
    test_swatch_read(note,text,sizeof(text));assert(strstr(text," sample=2 at="));
    /* The gate has the thread again: STEP_HANG_END with the samples, the hang's length and how it ended. */
    swatch_wait();swatch_poll();assert(!swatch_open && swatch_lines==3);
    test_swatch_read(note,text,sizeof(text));
    assert(test_swatch_count(text,"[X4LAN] NATIVE_GATE STEP_HANG_END tick=8161 ms=")==1 && strstr(text," samples=2 at=20") && strstr(text,"Z ended=wait\r\n"));
    assert(swatch_longest_ms>=TEST_SWATCH_MS);
    /* X4's world teardown and held passes are named; a gate stop ends the hang. */
    *(uint32_t*)(X4P(MT_APP_FLAGS))=MT_TEARDOWN;mt_region.held=1;
    InterlockedExchange64(&swatch_since,0);swatch_poll();
    test_swatch_back(TEST_SWATCH_MS+20);InterlockedExchange(&swatch_where,SWATCH_LOOP);swatch_poll();
    assert(swatch_open && swatch_hangs==2 && swatch_lines==4);
    test_swatch_read(note,text,sizeof(text));assert(strstr(text," where=loop loading=0 teardown=1 held=2 "));
    *(uint32_t*)(X4P(MT_APP_FLAGS))=0;mt_region.held=0;
    /* Waiting for X4's own pass to park between two steps is this client's time: where=pass. */
    swatch_wait();swatch_poll();assert(!swatch_open && swatch_lines==5);   /* the loop stretch ends: ended=wait */
    swatch_mark(SWATCH_PASS,0);swatch_poll();assert(!swatch_open);
    test_swatch_back(TEST_SWATCH_MS+20);InterlockedExchange(&swatch_where,SWATCH_PASS);swatch_poll();   /* back() sets frame */assert(swatch_open && swatch_hangs==3 && swatch_lines==6);
    test_swatch_read(note,text,sizeof(text));assert(strstr(text," where=pass loading=0 ") && !strcmp(swatch_name(SWATCH_PASS),"pass"));
    stats.active=0;swatch_poll();assert(!swatch_open && swatch_lines==7);
    test_swatch_read(note,text,sizeof(text));assert(strstr(text,"ended=stopped\r\n"));
    stats.active=1;
    /* A thread the watch cannot open is named, never sampled: frame=none. */
    ui_thread=0;swatch_threads[1].id=0;if(swatch_threads[1].handle) CloseHandle(swatch_threads[1].handle);swatch_threads[1].handle=NULL;
    InterlockedExchange64(&swatch_since,0);swatch_poll();test_swatch_back(TEST_SWATCH_MS+20);swatch_poll();
    test_swatch_read(note,text,sizeof(text));assert(strstr(text," frame=none\r\n") && swatch_lines==8);
    swatch_mark(SWATCH_GATE,0);swatch_poll();assert(swatch_lines==9);   /* the next stretch (the frame came back to the gate) */
    test_swatch_read(note,text,sizeof(text));assert(test_swatch_count(text,"Z ended=gate\r\n")==1);
    ui_thread=ui_id;
    /* Past SWATCH_HANGS hangs: counted, no lines. */
    swatch_hangs=SWATCH_HANGS;const LONG64 lines=swatch_lines;
    InterlockedExchange64(&swatch_since,0);swatch_poll();test_swatch_back(TEST_SWATCH_MS+20);swatch_poll();
    assert(swatch_open && swatch_hangs==SWATCH_HANGS+1 && swatch_lines==lines);
    swatch_wait();swatch_poll();assert(!swatch_open && swatch_lines==lines);
    {   char status[384],want[64];snprintf(want,sizeof(want),"armed=0 threshold_ms=60000 hangs=%u ",SWATCH_HANGS+1);
        assert(swatch_status(status,sizeof(status)) && strstr(status,want) && strstr(status," faults=0 "));}
    assert(!crash_note_quiet);   /* quiet only while the watch reads */
    {   /* A walk that faults (live 4 Dec: a stale frame of a thread that ran on) ends there, counted. Here the return
         * address is on a page that cannot be read: a non-leaf function at its first byte pops it from there. */
        unsigned char *pages=VirtualAlloc(NULL,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);DWORD was=0;
        assert(pages && VirtualProtect(pages+4096,4096,PAGE_NOACCESS,&was));
        CONTEXT c;memset(&c,0,sizeof(c));uintptr_t pcs[4];int faulted=0;const LONG64 faults=swatch_faults;
        c.Rip=(DWORD64)(uintptr_t)swatch_stack;c.Rsp=(DWORD64)(uintptr_t)(pages+4096);
        const unsigned n=swatch_walk(&c,(uintptr_t)pages,(uintptr_t)(pages+8192),pcs,4,&faulted);
        assert(n==1 && pcs[0]==(uintptr_t)swatch_stack && faulted && swatch_faults==faults+1);
        VirtualFree(pages,0,MEM_RELEASE);
    }
    /* The thread: refused below the poll period, armed at it, polling; a second arm (a reloaded UI) takes the new threshold. */
    test_swatch_reset();stats.active=0;
    assert(!swatch_arm(SWATCH_PERIOD_MS-1) && !swatch_armed);
    assert(swatch_arm(2000) && swatch_armed && swatch_threshold_ms==2000);
    for(unsigned i=0;i<40 && swatch_polls<2;i++) Sleep(50);
    assert(swatch_polls>=2 && swatch_arm(3000) && swatch_threshold_ms==3000);
    {   char status[384];assert(swatch_status(status,sizeof(status)) && strstr(status,"armed=1 threshold_ms=3000 ") && strstr(status," stage=watching"));}
    swatch_stop();assert(!swatch_armed && !swatch_handle);
    SetEvent(test_swatch_release);WaitForSingleObject(main_h,2000);WaitForSingleObject(ui_h,2000);
    CloseHandle(main_h);CloseHandle(ui_h);CloseHandle(test_swatch_release);
    test_swatch_reset();swatch_threshold_ms=0;swatch_stage="off";
    stats.issued=saved_issued;stats.active=saved_active;main_thread=saved_main;ui_thread=saved_ui;boot_mode=saved_boot;boot_phase=saved_phase;
    memcpy(crash_note_path,saved_paths,sizeof(saved_paths));DeleteFileA(note);
}
