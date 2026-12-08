/* Periodic save (native_gate_save_every; play overlays: tools/build_play_overlay.py --save-every).
 * Every client of a session saves the world at the same tick boundaries while the session runs on, so that a split
 * that shows after an hour can be approached from a save a few minutes before it instead of from the session's start
 * (two idle two-client sessions of 15 Nov split near ticks 88,000 and 111,000, an hour in; a rerun from the start
 * costs that hour each time).
 * The save is the join save's (lockstep_join.h, report section 3): GameClass::Save called at the gate's frame boundary
 * after step T, on the main thread with the MoveWorker's clock, view and RNG word, after the same checks (the pinned
 * routines, no engine save pending, IsSavingPossible). No side table and no package: the file is X4's own save,
 * <save folder>/mpsave/s<T>.xml.gz, with its SHA-256 in the result.
 * A save has effects on the world that saved it (the join module carries them to the clients that do not save). Here
 * every client saves at the same T, so the effects are the same everywhere; a client that could not save says so
 * (state failed and why) and the session runs on, and that row then names a difference between the clients.
 *   gate.save_arm(T, save_folder[, drop[, raw[, level]]])   UI thread, T at least 2 ticks ahead; 1 armed. drop: the tick
 *                                   of an older periodic save whose file goes once this one is written (0 or absent:
 *                                   none); raw 1: without X4's compression; level 1-9: X4's deflate level for this save
 *   gate.save_result()              'state|T|bytes|sha256|save_ms|why' of the last arming (idle, armed, saved, failed;
 *                                   done from a gate without jobs)
 *   gate.save_result(T)             the same of save T's job (hashing, done, failed), or of the arming when it is T
 *   gate.save_file(T)               save T's file once its hash is done, relative to the save folder (mpsave/s<T>.xml or
 *                                   .xml.gz); without T the last such
 * Raw (gate.save_arm's fourth argument 1; native_gate_save_raw, opt-in since rc3): the save is written without X4's
 * compression. Each such save held every client's step 2.9-3.1 s in the 3 Dec playtest (the hitch report: periodic,
 * milestone and player saves alike), nearly all of it X4's compression of the XML on the main thread. GameClass::Save
 * 0x9f0dd0 reads X4's compresssaves byte once (movzx r14d, byte [rip+d] at 0x9f0f3a, inside the join pins' copy of the
 * function) and hands that copy to its writer 0xa51170 (the .xml.gz or .xml name and the deflate), which runs inside the
 * call; so the byte is 0 for that one call on the main thread and back right after, and nothing else saves meanwhile.
 * The file is then mpsave/s<T>.xml, its SHA-256 the XML's (equal on every client that saved the same world); x4ls play
 * gzips the collected file at low priority (src/lockstep/launcher/saves.py). The hot-join capture's save (lockstep_join.h)
 * is not this routine and stays compressed. A byte that is not where the pin says: the save is made compressed, as before
 * (psave_raw_missing counts it).
 * Level (gate.save_arm's fifth argument; native_gate_save_level=1, a session default, 4 Dec): X4's deflate level for the
 * save's call alone. X4 writes the save through zlib 1.2.11's gz layer (gz_init 0x12d2cc0 calls deflateInit2_ 0x12d5260,
 * its only caller; the save's header says XFL 0, a level of 2-8: zlib's default 6), and its compression runs on one job
 * thread that the main thread waits for: on a friend's 136 MB save (8.00, ~700k objects; 2 clients, 4 Dec) that thread
 * was 99% busy through the 13.4 s hold, and the main thread spent 45% of the hold waiting for it (xsamp/xcpu, read only).
 * deflateInit2_ picks its level by 'cmp edx,-1; mov esi,6; cmovne esi,edx' (0x12d52b6, 11 bytes); for the save's call
 * those bytes are 'mov esi,L' and a 6-byte nop, and they are back right after it (the gz stream is opened, written and
 * closed inside the call; nothing else deflates meanwhile). Level 1 (deflate_fast) is about twice as fast as 6 and its
 * file is a standard .xml.gz, somewhat larger. Raw wins over a level (no compression at all). Bytes that are not the
 * expected ones (another build): the save at X4's own level, counted (psave_level_missing). The bytes and their writer
 * (save_level_begin, save_level_end) are in lockstep_join.h, which the hot-join save shares.
 * The hash off the step (4 Dec): X4's save is made at the boundary after step T as before; the file's SHA-256 and the
 * drop of the older save then run on a thread of their own (a job), so the step goes on. The hash read in the step held
 * every client 3.8 s more than X4's raw save on the second test PC (svraw2: 6.1-6.5 s vs 2.3-2.7 s): the first open of a
 * freshly written 336 MB file is when the antivirus's real-time scan reads it (on this PC 4.3 s for the first read of a
 * new 328 MB file, 0.25 s for the second; 0.03 s for the 28 MB .xml.gz).
 * What the clients decide from a save stays on the step's clock: gate.save_result() (the last arming) says 'saved' at the
 * first tick past T on every client that saved, whatever its job's progress, and a new save can be armed while a job
 * runs. What waits for the hash reads the job: gate.save_result(T) is 'hashing' until the hash is there, then 'done'
 * with bytes and SHA-256 (or 'failed', why save_file); gate.save_file(T) names the file only then. The probe writes its
 * PERIODIC_SAVE / MILESTONE_SAVE / PLAYER_SAVE 'saved' rows from that, and x4ls collects a save, writes its sidecar and
 * offers it to continue only from such a row, so nothing takes a save whose hash is not done. A job that cannot be
 * started (no thread, or eight still hashing): the hash on the step, as before.
 * Gzip off the step (gate.save_arm's fourth argument 2; native_gate_save_gzip, opt-in, 7 Dec). The user's 2-player
 * games of 7 Dec: every save held both PCs 2.64-2.85 s, X4's save itself 1.82-1.99 s on the host (its step was late by just
 * that) and about 0.9 s more on the other PC; at level 1 X4's one deflate thread is most of it (zlib level 1 on that save's
 * 381 MB XML: 1.43 s on one thread). So X4 writes the XML without compression (as raw) and the job compresses it with the
 * gate's own gzip writer (lockstep_deflate.h, half the processors, as the hot-join save: join_save_gzip) into the same
 * mpsave/s<T>.xml.gz, deletes the XML on a thread of its own at the lowest priority and hashes the .xml.gz: the file, its name,
 * the rows and the sidecar are those of a compressed save, and the gzip writer's output is a function of the XML alone (its
 * 4 MB chunks are compressed apart and joined in order, whatever the thread count), so every client that saved the same world
 * has the same file and hash. The raw XML is several times the .xml.gz on disk while it lives, and a disk that seeks pays
 * for writing it more than the deflate cost: the switch applies only to a save folder on a volume without a seek penalty
 * (IOCTL_STORAGE_QUERY_PROPERTY's StorageDeviceSeekPenaltyProperty: an SSD) with at least PSAVE_GZIP_FREE free; any other
 * (a hard disk, a volume that does not answer, little room) saves at the level as before (psave_gzip_level counts them). A
 * gzip that fails leaves the XML and hashes it as a raw save does (psave_gzip_failed). Measured live (7 Dec, two clients on
 * the second test PC, one disk, the same 381 MB XML): X4's save 3.44-3.49 s against 3.07-3.08 s at level 1, and both clients
 * stalled 4.3 s about ten seconds later, at a stand-up's synchronous loads, while the XML was read, gzipped and deleted. So it
 * is opt-in; level 1 stays the default. */
#include <winioctl.h>   /* the save folder's volume: StorageDeviceSeekPenaltyProperty (WIN32_LEAN_AND_MEAN leaves it out) */
#define PSAVE_FLAG_READ 0x9f0f3au   /* in GameClass::Save (JOIN_SAVE): movzx r14d, byte [rip+d32] */
#define PSAVE_GZIP_FREE ((uint64_t)8u<<30)   /* free bytes the save folder's volume needs for the raw XML (the largest saves: ~1.6 GB) */
enum {PSAVE_IDLE,PSAVE_ARMED,PSAVE_DONE,PSAVE_FAILED,PSAVE_SAVED,PSAVE_HASHING};
static const char *const psave_states[]={"idle","armed","done","failed","saved","hashing"};
typedef struct {
    int state,raw,level,gzip;uint64_t tick,drop,save_us;uintptr_t mw_tls;WCHAR folder[MAX_PATH];char name[32],why[64];
} psave_state;
/* A save X4 made: its hash and the older save's drop, on its own thread. The job's thread writes the result first and
 * the state last (interlocked); the step's side reads the state first. */
typedef struct {
    volatile LONG state;int first_gz,written_raw,gzip;unsigned seq;uint64_t tick,drop,bytes,save_us,gzip_us;WCHAR folder[MAX_PATH];
    char name[32],why[64];unsigned char sha[32];HANDLE thread;
} psave_job;
#define PSAVE_JOBS 8                 /* with threads; one more (the last) for a save while all eight still hash, on the step */
static psave_state psave;
static psave_job psave_jobs[PSAVE_JOBS+1];
static unsigned psave_job_seq;
static volatile LONG psave_saves,psave_failures;static unsigned psave_raw_missing,psave_jobs_inline,psave_level_missing,psave_level_saves;
static volatile LONG psave_gzip_saves,psave_gzip_failed;static unsigned psave_gzip_level;   /* gzip off the step: made, failed, at the level instead */
static volatile LONG64 psave_gzip_us_last;
/* The save folder's volume for gzip off the step: 1 when it has no seek penalty (an SSD) and PSAVE_GZIP_FREE free; tests set
 * their own answer (psave_gzip_volume_test: 1 or 0). */
static int psave_gzip_volume_test=-1;
static int psave_gzip_volume(const WCHAR *folder) {
    if(psave_gzip_volume_test>=0) return psave_gzip_volume_test;
    WCHAR root[MAX_PATH],device[MAX_PATH];ULARGE_INTEGER avail;
    if(!GetVolumePathNameW(folder,root,MAX_PATH) || !GetDiskFreeSpaceExW(folder,&avail,NULL,NULL) || avail.QuadPart<PSAVE_GZIP_FREE) return 0;
    size_t n=wcslen(root);
    if(n<2 || root[1]!=L':') return 0;   /* a drive letter only (a mounted folder or a share: the level) */
    _snwprintf(device,MAX_PATH,L"\\\\.\\%c:",root[0]);
    HANDLE h=CreateFileW(device,0,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
    if(h==INVALID_HANDLE_VALUE) return 0;
    STORAGE_PROPERTY_QUERY q;memset(&q,0,sizeof(q));q.PropertyId=StorageDeviceSeekPenaltyProperty;q.QueryType=PropertyStandardQuery;
    DEVICE_SEEK_PENALTY_DESCRIPTOR d;memset(&d,0,sizeof(d));DWORD got=0;
    const BOOL ok=DeviceIoControl(h,IOCTL_STORAGE_QUERY_PROPERTY,&q,sizeof(q),&d,sizeof(d),&got,NULL);
    CloseHandle(h);
    return ok && got>=sizeof(d) && !d.IncursSeekPenalty;
}
static HANDLE psave_hold_test;       /* tests: a job's thread waits for this event first (its 'hashing' seen) */
static int psave_job_state(psave_job *j) {return (int)InterlockedCompareExchange(&j->state,0,0x7fffffff);}
/* X4's compresssaves byte, found through the save's own read of it (NULL when that instruction is not there); tests set
 * their own. */
static unsigned char *psave_flag_test;
static unsigned char *psave_compress_flag(void) {
    if(psave_flag_test) return psave_flag_test;
    static const unsigned char form[4]={0x44,0x0f,0xb6,0x35};
    if(!image) return NULL;
    const unsigned char *at=X4P(PSAVE_FLAG_READ);
    if(memcmp(at,form,4)) return NULL;
    int32_t d;memcpy(&d,at+4,4);return (unsigned char *)(at+8+d);
}
/* The engine's side of the boundary; tests put their own in. */
static int psave_checks_native(char *why,size_t capacity) {
    if(!join_pins_check(why,capacity)) return 0;
    if(*(volatile int *)(X4P(JOIN_SAVE_COUNTDOWN))) {snprintf(why,capacity,"engine_save_pending");return 0;}
    /* X4's answer is a code (1 = yes); 8 = an animation camera on X4's player (a sit-down or stand-up still playing), 5 no
     * player, 6/7 another save or load running, 9 a cutscene, 10 a conversation: kept in the row as is_saving_possible_<code>. */
    {const unsigned possible=(unsigned)((join_possible_fn)(X4P(JOIN_SAVE_POSSIBLE)))(X4P(JOIN_SAVE_GAME),0);
     if(possible!=1u) {snprintf(why,capacity,"is_saving_possible_%u",possible);return 0;}}
    if(*(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED))) *(volatile unsigned char *)(X4P(JOIN_SAVE_MODIFIED))=0;   /* as the join save */
    return 1;
}
static int psave_save_native(const char *file,const char *title) {return join_save_with_tls(file,title,psave.mw_tls);}
static int (*psave_checks)(char *,size_t)=psave_checks_native;
static int (*psave_save)(const char *,const char *)=psave_save_native;
static void psave_fail(const char *why) {
    psave.state=PSAVE_FAILED;snprintf(psave.why,sizeof(psave.why),"%s",why);InterlockedIncrement(&psave_failures);
}
/* The arming itself (folder: the profile's save folder, wide). */
static void psave_arm_at(uint64_t tick,uint64_t drop,const WCHAR *folder,uintptr_t worker_tls) {
    memset(&psave,0,sizeof(psave));
    psave.tick=tick;psave.drop=drop<tick?drop:0;psave.mw_tls=worker_tls;snprintf(psave.name,sizeof(psave.name),"s%llu",(unsigned long long)tick);
    wcsncpy(psave.folder,folder,MAX_PATH-1);
    size_t n=wcslen(psave.folder);
    if(n && n<MAX_PATH-1 && psave.folder[n-1]!=L'\\' && psave.folder[n-1]!=L'/') wcscat(psave.folder,L"\\");
    psave.state=PSAVE_ARMED;
}
static int psave_arm(uint64_t tick,const char *folder,uint64_t drop,int raw,int level) {
    if(!stats.active || !accept_ui() || psave.state==PSAVE_ARMED || (boot_mode && boot_phase<3) || tick<=stats.issued+1 || tick>0xffffffffu)
        return 0;
    WCHAR wide[MAX_PATH];
    if(!folder || !join_wide(folder,wide,MAX_PATH-48)) return 0;
    psave_arm_at(tick,drop,wide,(uintptr_t)join_tls_block());psave.raw=raw!=0;psave.level=level>=1 && level<=9?level:0;
    if(raw==2) {   /* gzip off the step where the folder's volume suits it, else the level */
        psave.gzip=psave_gzip_volume(wide);
        if(!psave.gzip) {psave.raw=0;++psave_gzip_level;}
    }
    (void)join_pins_pristine();   /* the file read here, on the UI thread; the boundary answers from it */
    if(!join_pins_baseline()) psave_fail("memory");
    return 1;
}
/* A job: the file's hash (the form written first: a stale file of the other form may lie there from an older session),
 * the older save's drop, then its state. */
static void psave_job_run(psave_job *j) {
    WCHAR dir[MAX_PATH],path[MAX_PATH];int found=0;
    if(j->gzip && _snwprintf(dir,MAX_PATH,L"%lsmpsave",j->folder)>=0) {   /* the XML X4 wrote -> s<T>.xml.gz, its hash the .gz's */
        WCHAR gz[MAX_PATH];LARGE_INTEGER a,b,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);
        if(_snwprintf(path,MAX_PATH,L"%ls\\%hs.xml",dir,j->name)>=0 && _snwprintf(gz,MAX_PATH,L"%ls\\%hs.xml.gz",dir,j->name)>=0 &&
           GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES) {
            found=join_save_gzip(path,gz,j->sha,&j->bytes);
            if(found) {
                j->written_raw=0;InterlockedIncrement(&psave_gzip_saves);QueryPerformanceCounter(&b);
                j->gzip_us=f.QuadPart?(uint64_t)((b.QuadPart-a.QuadPart)*1000000/f.QuadPart):0;InterlockedExchange64(&psave_gzip_us_last,(LONG64)j->gzip_us);
            } else InterlockedIncrement(&psave_gzip_failed);   /* the XML stays: hashed below as a raw save */
        }
    }
    if(!found && _snwprintf(dir,MAX_PATH,L"%lsmpsave",j->folder)>=0)
        for(int k=0;k<2 && !found;k++) {
            const int gz=k?!j->first_gz:j->first_gz;
            if(_snwprintf(path,MAX_PATH,L"%ls\\%hs.%ls",dir,j->name,gz?L"xml.gz":L"xml")<0) break;
            found=join_file_sha(path,j->sha,&j->bytes);
            if(found) j->written_raw=!gz;
        }
    if(!found) {
        snprintf(j->why,sizeof(j->why),"save_file");InterlockedIncrement(&psave_failures);InterlockedExchange(&j->state,PSAVE_FAILED);
        return;
    }
    if(j->drop) for(int gz=1;gz>=0;gz--)   /* the save K saves back (the launcher may have collected it already) */
        if(_snwprintf(path,MAX_PATH,L"%ls\\s%llu.%ls",dir,(unsigned long long)j->drop,gz?L"xml.gz":L"xml")>0) DeleteFileW(path);
    InterlockedIncrement(&psave_saves);InterlockedExchange(&j->state,PSAVE_DONE);
}
static DWORD WINAPI psave_job_main(LPVOID arg) {
    if(psave_hold_test) WaitForSingleObject(psave_hold_test,INFINITE);
    psave_job_run((psave_job *)arg);return 0;
}
/* Save T's job (the newest of that tick; T 0: the newest done one), NULL when there is none. */
static psave_job *psave_job_of(uint64_t tick) {
    psave_job *best=NULL;
    for(int i=0;i<=PSAVE_JOBS;i++) {
        psave_job *const j=&psave_jobs[i];const int state=psave_job_state(j);
        if(state && (tick?j->tick==tick:state==PSAVE_DONE) && (!best || j->seq>best->seq)) best=j;
    }
    return best;
}
/* At the frame boundary after every step (beside join_boundary); the save after step T. */
static void psave_boundary(uint64_t completed) {
    if(psave.state!=PSAVE_ARMED) return;
    if(completed!=psave.tick) {if(completed>psave.tick) psave_fail("tick_passed");return;}
    LARGE_INTEGER t0,t1,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&t0);
    char why[64];WCHAR dir[MAX_PATH];
    if(!psave_checks(why,sizeof(why))) {psave_fail(why);return;}
    if(_snwprintf(dir,MAX_PATH,L"%lsmpsave",psave.folder)<0 || (!CreateDirectoryW(dir,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)) {psave_fail("mpsave_folder");return;}
    char file[48],title[48];
    snprintf(file,sizeof(file),"mpsave\\%s",psave.name);snprintf(title,sizeof(title),"MP save %llu",(unsigned long long)completed);
    /* Raw: X4's compression off for this one call (see the head of this file). */
    unsigned char *const flag=psave.raw?psave_compress_flag():NULL;
    if(psave.raw && !flag) ++psave_raw_missing;
    const unsigned char was=flag?*(volatile unsigned char *)flag:0;
    if(flag) *(volatile unsigned char *)flag=0;
    /* Level: X4's deflate level for this one call (see the head of this file); raw needs none. */
    unsigned char *const site=save_level_begin(flag?0:psave.level,&psave_level_saves,&psave_level_missing);
    const int saved=psave_save(file,title);
    save_level_end(site);
    if(flag) *(volatile unsigned char *)flag=was;
    QueryPerformanceCounter(&t1);psave.save_us=(uint64_t)((t1.QuadPart-t0.QuadPart)*1000000/f.QuadPart);
    if(!saved) {psave_fail("engine_save");return;}
    /* The job: a free one (the oldest), its thread at below normal; eight still hashing (the last slot) or no thread: the
     * hash here, as before. */
    psave_job *j=&psave_jobs[PSAVE_JOBS];
    for(int i=0;i<PSAVE_JOBS;i++)
        if(psave_job_state(&psave_jobs[i])!=PSAVE_HASHING && (j==&psave_jobs[PSAVE_JOBS] || psave_jobs[i].seq<j->seq)) j=&psave_jobs[i];
    psave.state=PSAVE_SAVED;
    if(j->thread) {CloseHandle(j->thread);j->thread=NULL;}   /* its thread is past its last write */
    memset((void *)j,0,sizeof(*j));
    j->first_gz=!flag || !was;j->seq=++psave_job_seq;j->tick=psave.tick;j->drop=psave.drop;j->save_us=psave.save_us;
    j->gzip=psave.gzip && flag && was;   /* X4 wrote the XML because of this save's switch (a profile without compression: as raw) */
    memcpy(j->folder,psave.folder,sizeof(j->folder));memcpy(j->name,psave.name,sizeof(j->name));
    InterlockedExchange(&j->state,PSAVE_HASHING);
    if(j!=&psave_jobs[PSAVE_JOBS]) {
        j->thread=CreateThread(NULL,0,psave_job_main,j,0,NULL);
        if(j->thread) {SetThreadPriority(j->thread,THREAD_PRIORITY_BELOW_NORMAL);return;}
    }
    ++psave_jobs_inline;psave_job_run(j);
}
/* Save T's file once its hash is done (T 0: the newest such): mpsave/s<T>.xml or .xml.gz; 0 before. */
static size_t psave_file(uint64_t tick,char *out,size_t capacity) {
    psave_job *const j=psave_job_of(tick);
    if(!j || psave_job_state(j)!=PSAVE_DONE) return 0;
    const int n=snprintf(out,capacity,"mpsave/%s.%s",j->name,j->written_raw?"xml":"xml.gz");
    return n>0 && (size_t)n<capacity?(size_t)n:0;
}
/* T 0: the last arming ('saved' once X4's save is made: the same tick on every client); T: save T's job, or the arming
 * when it is T and has no job (armed, failed before X4 saved), or idle. */
static size_t psave_result(uint64_t tick,char *out,size_t capacity) {
    char sha[65]="-";int n;
    psave_job *const j=tick?psave_job_of(tick):NULL;
    if(j) {
        const int state=psave_job_state(j);
        if(state==PSAVE_DONE) hex32(j->sha,sha);
        n=snprintf(out,capacity,"%s|%llu|%llu|%s|%llu|%s",psave_states[state],(unsigned long long)j->tick,
                   (unsigned long long)(state==PSAVE_DONE?j->bytes:0),sha,(unsigned long long)(j->save_us/1000u),
                   state==PSAVE_FAILED && j->why[0]?j->why:"-");
    } else if(!tick || tick==psave.tick)
        n=snprintf(out,capacity,"%s|%llu|0|-|%llu|%s",psave_states[psave.state],(unsigned long long)psave.tick,
                   (unsigned long long)(psave.save_us/1000u),psave.why[0]?psave.why:"-");
    else n=snprintf(out,capacity,"idle|%llu|0|-|0|-",(unsigned long long)tick);
    return n>0 && (size_t)n<capacity?(size_t)n:0;
}
