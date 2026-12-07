/* Background jobs of the simulation on the tick (native_gate_area_jobs, a session default; Windows gate).
 *
 * Found with the periodic saves of a two-client session that split 47 minutes in (16 Nov): the saves of minute 20, 30
 * and 40, all taken while the session still counted as in sync, already differed in one thing. A sector's resource
 * areas (the mining regions' yield) had their next activation scheduled a few ticks apart on the two clients, in both
 * directions:
 *     <event event="resourceareaactivated" time="4405.459" area="[..]"/>   against   time="4405.392"
 * one area at minute 20, four at minute 30, eight at minute 40. The world census does not cover those records, so the
 * session ran on; miners then find different resources, FindClosestResource makes a temp zone on one client that the
 * other does not need, and the runtime IDs part (the split the relay finally names; the same four allocation stacks
 * under Sector::CreateTempZone in two sessions).
 *
 * Mechanism (X4 9.00, static). A sector asks for an area's content through 0x7801c0, which ends by queuing a job on
 * the JobThreadManager (0x78057a: QueueJob 0x14bc2d0, callback thunk 0x7bbc70, payload {query object, body 0x77e200,
 * .., cleanup}). The body runs the spatial query on a job thread and ends by posting an event on the sector through
 * the deferred post (0x77e693: 0x99a720, event vtable 0x2ba5cd8). A job thread never syncs its TLS game time, so that
 * event is due "now": the simulation takes it in whichever tick the job happened to finish before. The sector's
 * handler (0x7805b0, through its vtable entry 0x785170) then stamps the area with that tick's time (+0x90) and posts
 * U::ResourceAreaActivatedEvent with it. A few milliseconds of job time decide the tick; two clients on one PC, or
 * one of them under load, differ.
 *
 * The fix: that QueueJob call is answered here and the job runs at once on the asking thread, the way the pathing
 * batch jobs do (lockstep_travel_determinism.h): the callback thunk on the caller's own payload, with a job thread's
 * TLS context (game time 0, the published view, a random stream keyed by the tick), so what it posts is there at the
 * tick of the request on every client. With it the saves of minute 10 to 60 of a session were equal, and the session
 * passed minute 47.
 *
 * The second job (the same session, split at minute 61, like two sessions the night before): the construction ID
 * counter (0x38f4dd0, in the pilot digest's UIBUILD field) stood 7 apart at one tick with the world's saves equal 49
 * seconds earlier. One of the counter's users is the construction sequence generator 0xd5c6f0, and the script action
 * create_construction_sequence (0xc24970) either calls it or QUEUES it (0xc25003: the same QueueJob, thunk 0xe77630,
 * the same payload shape): a station's planned modules then get their construction IDs, and their random picks, on a
 * job thread at whatever tick it runs. The same answer: the job runs at the request. With both sites a two-client
 * session ran its 100 minutes in sync (82 area jobs and 25 construction jobs on each client; the saves of minute 90
 * equal but for the listing order of the economy log's removed stations, whose IDs agree).
 *
 * The third job (found by reading every QueueJob call of the image, not seen in a session): a resource probe's scan.
 * The probe asks through 0x76af50, which queues at 0x76b288 (thunk 0x7bb5d0, body 0x76ae40); the body measures how
 * much of a resource area the probe covers and posts U::SetDetectedResourceAreaOverlapFractionEvent (vtable
 * 0x2ba5ca0) on the sector with the job thread's game time, 0, the same way as the first job: the area's detected
 * fraction changes in whichever tick the job finished before. It runs at the request as well. (The image's other
 * QueueJob calls are physics, pathing - lockstep_travel_determinism.h - graphics, XML output and the save list's
 * directory scan 0x9e5fc0; none of those post into the simulation this way.) Run live with the script op probe_far
 * (a probe at the first ore of the galaxy; a probe in a sector without resource areas asks for nothing): each probe
 * asked for four scans, and both clients ran them at the request (inlined=../../8 after two probes).
 *
 * Any other job through these calls, or a payload that is not that site's job, is queued as X4 queues it, and so is
 * a job asked by a thread without the game's thread context. Each site is pinned (the asking block, the thunk, the
 * body) and goes in alone; a build that differs keeps X4's call.
 * Status installed=<sites>/3 why= inlined=<area>/<construction>/<probe> forwarded= failed=. */
#define AREAJ_QUEUE 0x14bc2d0u
#define AREAJ_DOMAIN 0x58344c415245414aULL /* "X4LAREAJ" */
#define AREAJ_SITES 3u
typedef int (*areaj_queue_fn)(void *,void *,void *,unsigned,unsigned);
typedef void (*areaj_job_fn)(void *,void *);
typedef struct {
    const char *name;
    unsigned site,stub;                    /* the QueueJob call; its stub on the slots' near page */
    unsigned ask,ask_size;const char *ask_sha;       /* the code that builds the payload and queues */
    unsigned thunk,thunk_size;const char *thunk_sha; /* the callback: body(object), then the cleanup */
    unsigned body,body_size;const char *body_sha;
    int installed;unsigned char patched[5];volatile LONG64 inlined;
} areaj_site;
static areaj_site areaj_sites[AREAJ_SITES]={
    {"area",0x78057au,0x4a0u,
     0x7801c0u,0x3e0u,"227707011b5f879eb1e91ac0a76578e6fc226f32318ea24575b627389c43bdcd",
     0x7bbc70u,0x57u,"a281241342e75fb3de7910e0a0ddf72110e1cb0e2046d2eafada5b0774a1ae03",
     0x77e200u,0x55cu,"b0ed49645b0749e767e322ccf9557eb6feee811a2cc46173df8869ce2e7bf29d",0,{0},0},
    {"construction",0xc25003u,0x4c0u,
     0xc24fb0u,0x60u,"e51b5a71d9ebaf72477cb7ca5af0277b0e7a7594e3c79cb5c4134e51d6732037",
     0xe77630u,0x61u,"3f98153845f025bf797323d26b2e1aa47a04ceba99cf5c2a90fe77449a0ce65b",
     0xd5c6f0u,0x3080u,"f12d5b8271f1b47c01266fadca61322e98b50a08f66ce361ac1f0329327169bc",0,{0},0},
    {"probe",0x76b288u,0x4e0u,
     0x76af50u,0x3ebu,"a0fdd6338defd38262a1e52276e5c351116f7d5339870d09f9570ef4bef3bcfe",
     0x7bb5d0u,0x7bu,"3a40f020fab2bafd1e44bbfa831a7ddf3ff5f40641391bca5f990c5f5597e2e7",
     0x76ae40u,0x10du,"655a4bcee772c939282bf480f614ff31e329ab0deadf939f78fc9d59d731a944",0,{0},0},
};
static const char *const areaj_pin_why[AREAJ_SITES]={"pin_area","pin_construction","pin_probe"};
static const char *const areaj_site_why[AREAJ_SITES]={"site_area","site_construction","site_probe"};
static const char *areaj_why="-";
static volatile LONG64 areaj_forwarded,areaj_failed;
static volatile LONG areaj_ordinal;
static uint64_t areaj_tick=UINT64_MAX;
/* tests: in place of the job's thunk */
static areaj_job_fn areaj_job_test;
/* A site's job: its callback, and a payload {object, the body's address, ...} (0x780540.., 0xc24fc7.. build them). */
static areaj_site *areaj_site_of(const void *cb,const void *payload) {
    void *object=NULL,*fn=NULL;
    if(!cb || !payload || !read_local(payload,&object,8) || !read_local((const unsigned char*)payload+8,&fn,8) || !object) return NULL;
    for(unsigned i=0;i<AREAJ_SITES;i++)
        if(areaj_sites[i].installed && cb==(const void*)(X4P(areaj_sites[i].thunk)) && fn==(void*)(X4P(areaj_sites[i].body))) return &areaj_sites[i];
    return NULL;
}
/* The job's key: the tick and the job's place in it (the request's, inline or deferred alike). */
static uint64_t areaj_next_key(uint32_t *ordinal) {
    if(stats.issued!=areaj_tick) {areaj_tick=stats.issued;InterlockedExchange(&areaj_ordinal,0);}
    const uint32_t n=(uint32_t)InterlockedIncrement(&areaj_ordinal);if(ordinal) *ordinal=n;
    return lockstep_seed(AREAJ_DOMAIN,stats.issued,(uint64_t)n,0,0,0);
}
/* The job on the asking thread with a job thread's TLS context. 1: it ran. */
static int areaj_run_keyed(areaj_job_fn job,void *payload,unsigned char *tls,uint64_t key) {
    uint64_t saved_time,saved_previous,saved_rng,zero=0;uint32_t saved_view,zero_view=0;int ok=1;
    if(!tls) return 0;
    memcpy(&saved_time,tls+0x300,8);memcpy(&saved_previous,tls+0x328,8);memcpy(&saved_rng,tls+0x318,8);memcpy(&saved_view,tls+0x314,4);
    __try {
        __try {
            /* A JobThread never syncs TLS game time and reads the published view. */
            memcpy(tls+0x300,&zero,8);memcpy(tls+0x328,&zero,8);memcpy(tls+0x314,&zero_view,4);memcpy(tls+0x318,&key,8);
            job(payload,NULL);
        } __finally {
            memcpy(tls+0x300,&saved_time,8);memcpy(tls+0x328,&saved_previous,8);memcpy(tls+0x314,&saved_view,4);memcpy(tls+0x318,&saved_rng,8);
        }
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {ok=0;}
    return ok;
}
static int areaj_run(areaj_job_fn job,void *payload,unsigned char *tls) {
    if(!tls) return 0;
    return areaj_run_keyed(job,payload,tls,areaj_next_key(NULL));
}
static int areaj_defer(areaj_queue_fn queue,void *mgr,void *cb,void *payload,unsigned cat,unsigned prio,uint64_t *key);
static int areaj_installed_count(void);
static int areaj_queue_impl(areaj_queue_fn queue,unsigned char *tls,void *mgr,void *cb,void *payload,unsigned cat,unsigned prio) {
    areaj_site *s=tls?areaj_site_of(cb,payload):NULL;
    if(!s) {InterlockedIncrement64(&areaj_forwarded);return queue(mgr,cb,payload,cat,prio);}
    /* The area job off the simulation thread (areaj_defer); else, or in a save's window, at once. */
    uint64_t key=0;
    if(s==&areaj_sites[0] && areaj_defer(queue,mgr,cb,payload,cat,prio,&key)) return 0;
    /* A job that broke off has run in part: it is not queued a second time, only counted. */
    if(key?areaj_run_keyed(areaj_job_test?areaj_job_test:(areaj_job_fn)cb,payload,tls,key):
           areaj_run(areaj_job_test?areaj_job_test:(areaj_job_fn)cb,payload,tls)) InterlockedIncrement64(&s->inlined);
    else InterlockedIncrement64(&areaj_failed);
    return 0;
}
static __attribute__((noinline)) int areaj_queue(void *mgr,void *cb,void *payload,unsigned cat,unsigned prio) {
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    return areaj_queue_impl((areaj_queue_fn)(void*)(X4P(AREAJ_QUEUE)),slots?(unsigned char*)slots[0]:NULL,mgr,cb,payload,cat,prio);
}
/* ---- Deferred area jobs (6 Dec, spikes; native_gate_area_jobs_defer, a session default, off in mixed sessions) ----
 * Running the area job at its request put its whole cost on the simulation thread, and so on every client's step: the
 * spike stacks of 6 Dec (lockstep_sample_profile.h stack0=) show it under a script action (0xbf6970 -> 0x7812a0 ->
 * 0x7801c0 -> this call -> the body 0x77e200): a resource area placed by random tries, each try a spatial query of the
 * sector's regions (0x96f9d0, recursive 0x96fc20) down to U::SplineTubeBoundary (0x9728d0) and Math::BezierSpline's
 * closest point (0x14e55f0 -> 0x14e5010, logf). Runs x8/x9/sp1 (s15 session, 3 and 2 clients): six or seven such jobs in 9
 * minutes, 46-101 ms steps, and one of 587 ms (x8 tick 15997) on every client.
 * Now the job runs where X4 runs it, on a JobThreadManager thread, while the simulation goes on, and only its result is
 * placed on the tick: the request at tick T queues it (QueueJob, X4's own job threads, a thunk of ours) with the same
 * context as before (no synced game time, the published view, the stream keyed by T and the job's place in T); the body's
 * one post, the sector's event at 0x77e693 (PostEventDeferred 0x99a720), is taken from that thread and kept; at the gate
 * tick of T + AREAJ_DEFER_TICKS (main thread, the MoveWorker joined), in request order, the gate waits for the job if it
 * is still running and makes that post. So every client posts the same event at the same tick, as the inline run did at T;
 * the sector's area is activated a second later. A job still running at its release tick is waited for there, on every
 * client that has not finished it (the post exists only once the body returned; a job that broke off posts nothing), so
 * no client posts early, late or in part. What the body reads [F, 9.00]: the query object, which the asker 0x7801c0 fills
 * on the simulation thread at the request (the sector's weak reference +8, the resource definition +0x10, by value: the
 * candidate entries +0x20..+0x30 of 0x110 bytes with their transforms composed at the request, 0x3dde10 / 0x96e220, and the
 * start transform +0x40); the definitions those name (the resource's region definition [+0x10]+0x20/+0x28, the regions'
 * boundaries: U::SplineTubeBoundary and its Math splines, made with the galaxy, never changed by a step); its keyed stream
 * and game time 0. Nothing in it reads a live object's state, which is how X4 itself runs it beside the simulation; the
 * result is hashed (AREA_JOB_ROW hash=: the query's flags and the transform found, +0x38/+0x39 and +0x40..+0x80; q= the raw
 * bytes) so clients can be compared. A save (periodic,
 * milestone, a person's, a hot join's: areaj_window_at) gets a window: from T - AREAJ_WINDOW_BEFORE to T a request runs
 * at once and a job in flight is released at the window's start, so no save holds a job in flight and a joiner starts
 * with none, as every session client. A full table, a refused QueueJob or a job asked outside an admitted frame runs at
 * once as before. A job that does not end within AREAJ_JOIN_MS stops the gate (reason 259). */
#define AREAJ_POST 0x99a720u                 /* U::EventSource::PostEventDeferred(source, event, time) */
#define AREAJ_POST_SITE 0x77e693u            /* the area body's only post: the sector's event */
#define AREAJ_DEFER_TICKS 30u
#define AREAJ_DEFER_MAX 64u
#define AREAJ_WINDOW_BEFORE 6u
#define AREAJ_JOIN_MS 30000u
#define AREAJ_STOP_REASON 259u
#define AREAJ_PAYLOAD 0x98u                  /* QueueJob copies this much of a payload */
#define AREAJ_ROWS 256u
typedef void (*areaj_post_fn)(void *,void *,double);
typedef void (*areaj_body_fn)(void *);
enum {AREAJ_FREE,AREAJ_QUEUED,AREAJ_DONE,AREAJ_FAILED};
typedef struct {
    volatile LONG state;
    uint64_t tick,release,key,hash;uint32_t ordinal,us;
    unsigned char result[0x48];                   /* the query +0x38..+0x80 after the body (rows: q=) */
    void *cb;unsigned char payload[AREAJ_PAYLOAD],jtm[AREAJ_PAYLOAD];
    void *sector,*event;double time;int posted;
} areaj_job;
typedef struct {uint64_t tick,release,done_tick,hash;uint32_t ordinal,us,wait_us;uint8_t posted,failed;unsigned char result[0x48];} areaj_row;
static areaj_job areaj_jobs[AREAJ_DEFER_MAX];
static areaj_row areaj_rows[AREAJ_ROWS];
static volatile LONG64 areaj_row_head,areaj_row_tail;
static int areaj_defer_on,areaj_post_installed;
static __thread areaj_job *areaj_current;    /* the deferred job this thread runs now */
static uint64_t areaj_win_from,areaj_win_to; /* the latest save's window (0: none) */
static uint64_t areaj_deferred,areaj_released,areaj_waits,areaj_wait_us,areaj_wait_max_us,areaj_window_inline,areaj_full;
static volatile LONG64 areaj_bg_failed,areaj_posts_kept;
static const char *areaj_defer_why="-";
static unsigned char *areaj_page;static unsigned char areaj_post_patched[5];
static areaj_post_fn areaj_post_test;        /* tests: in place of PostEventDeferred */
static areaj_body_fn areaj_body_test;        /* tests: in place of the payload's body */
static void areaj_noop(void *object) {(void)object;}
/* Test only (native_gate_area_jobs_slow_ms on native_gate_area_jobs_slow_slot): every deferred job of this client sleeps this
 * long on its job thread before the body, as a slow PC's would; its release then waits (waits=) and nothing else changes. */
static unsigned areaj_slow_ms;
/* The query's result for the rows: its two flags (+0x38, +0x39) and the transform the tries found (+0x40..+0x80); not the six
 * padding bytes between them, which hold whatever the heap left (sp4, 6 Dec: the only bytes the two clients' dumps differed in). */
static uint64_t areaj_result_hash(const void *query) {
    unsigned char bytes[0x48];uint64_t h=0xcbf29ce484222325ULL;
    if(!query || !read_local((const unsigned char*)query+0x38,bytes,sizeof(bytes))) return 0;
    for(unsigned i=0;i<sizeof(bytes);i++) if(i<2 || i>=8) {h^=bytes[i];h*=0x100000001b3ULL;}
    return h;
}
/* On the job thread (tls: its X4 TLS block): the body with the request's context, its result hashed, then X4's thunk with
 * a no-op body for the cleanup (the payload's completion and the query's release). 1: it ran. */
static int areaj_exec(areaj_job *job,unsigned char *tls) {
    uint64_t saved_time,saved_previous,saved_rng,zero=0;uint32_t saved_view,zero_view=0;int ok=1;
    if(!tls) return 0;
    void *query=NULL,*body=NULL;memcpy(&query,job->payload,8);memcpy(&body,job->payload+8,8);
    memcpy(&saved_time,tls+0x300,8);memcpy(&saved_previous,tls+0x328,8);memcpy(&saved_rng,tls+0x318,8);memcpy(&saved_view,tls+0x314,4);
    __try {
        __try {
            memcpy(tls+0x300,&zero,8);memcpy(tls+0x328,&zero,8);memcpy(tls+0x314,&zero_view,4);memcpy(tls+0x318,&job->key,8);
            areaj_current=job;
            (areaj_body_test?areaj_body_test:(areaj_body_fn)body)(query);
            job->hash=areaj_result_hash(query);
            if(!query || !read_local((const unsigned char*)query+0x38,job->result,sizeof(job->result))) memset(job->result,0,sizeof(job->result));
            areaj_current=NULL;
            unsigned char cleanup[AREAJ_PAYLOAD];void *noop=(void*)areaj_noop;
            memcpy(cleanup,job->payload,AREAJ_PAYLOAD);memcpy(cleanup+8,&noop,8);
            (areaj_job_test?areaj_job_test:(areaj_job_fn)job->cb)(cleanup,NULL);
        } __finally {
            areaj_current=NULL;
            memcpy(tls+0x300,&saved_time,8);memcpy(tls+0x328,&saved_previous,8);memcpy(tls+0x314,&saved_view,4);memcpy(tls+0x318,&saved_rng,8);
        }
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {ok=0;}
    return ok;
}
/* QueueJob's callback (a job thread): payload copy +0 = the job. */
static void areaj_bg(void *payload,void *scratch) {
    (void)scratch;areaj_job *job=NULL;memcpy(&job,payload,8);
    if(!job) return;
    void **slots=*(void***)((unsigned char*)NtCurrentTeb()+0x58);
    LARGE_INTEGER a,b,f;QueryPerformanceCounter(&a);
    if(areaj_slow_ms) Sleep(areaj_slow_ms);
    const int ok=areaj_exec(job,slots?(unsigned char*)slots[0]:NULL);
    QueryPerformanceCounter(&b);QueryPerformanceFrequency(&f);
    job->us=f.QuadPart?(uint32_t)((b.QuadPart-a.QuadPart)*1000000/f.QuadPart):0;
    if(!ok) InterlockedIncrement64(&areaj_bg_failed);
    InterlockedExchange(&job->state,ok?AREAJ_DONE:AREAJ_FAILED);
}
/* The body's post (its call site goes through areaj_page): kept while a deferred job runs on this thread, with a reference
 * on the sector (the body lets its own go after the post), else X4's. */
static void areaj_post(void *sector,void *event,double time) {
    areaj_job *job=areaj_current;
    if(!job || job->posted || !sector) {(areaj_post_test?areaj_post_test:(areaj_post_fn)(void*)(X4P(AREAJ_POST)))(sector,event,time);return;}
    InterlockedIncrement((volatile LONG*)((unsigned char*)sector+0x40));
    job->sector=sector;job->event=event;job->time=time;job->posted=1;InterlockedIncrement64(&areaj_posts_kept);
}
/* The sector's reference let go as the body does (0x77e6aa..0x77e6ce): the last one marks it and calls its release. */
static void areaj_sector_release(void *sector) {
    unsigned char *s=sector;
    if(InterlockedExchangeAdd((volatile LONG*)(s+0x40),-1)!=1) return;
    if(InterlockedCompareExchange((volatile LONG*)(s+0x44),3,2)!=2) return;
    void **vtable=*(void***)(s+0x38);((void(*)(void*))vtable[0])(s+0x38);
}
static int areaj_live_request(void) {
    return areaj_defer_on && areaj_post_installed && stats.active && boot_phase==3 && GetCurrentThreadId()==ui_thread;
}
/* The request (MoveWorker): queued and 1, or 0 (run at once with *key: the place in the tick is taken either way). */
static int areaj_defer(areaj_queue_fn queue,void *mgr,void *cb,void *payload,unsigned cat,unsigned prio,uint64_t *key) {
    *key=0;
    if(!areaj_live_request()) return 0;
    uint32_t ordinal=0;*key=areaj_next_key(&ordinal);
    const uint64_t t=stats.issued;
    if(areaj_win_to && t>=areaj_win_from && t<=areaj_win_to) {++areaj_window_inline;return 0;}
    areaj_job *job=NULL;
    for(unsigned i=0;i<AREAJ_DEFER_MAX && !job;i++) if(InterlockedCompareExchange(&areaj_jobs[i].state,AREAJ_FREE,AREAJ_FREE)==AREAJ_FREE) job=&areaj_jobs[i];
    if(!job) {++areaj_full;return 0;}
    job->tick=t;job->ordinal=ordinal;job->key=*key;job->hash=0;job->us=0;job->cb=cb;
    job->release=t+AREAJ_DEFER_TICKS;
    if(areaj_win_to && t<areaj_win_from && job->release>areaj_win_from) job->release=areaj_win_from;
    memcpy(job->payload,payload,AREAJ_PAYLOAD);memset(job->jtm,0,AREAJ_PAYLOAD);memcpy(job->jtm,&job,8);
    job->sector=job->event=NULL;job->time=0;job->posted=0;
    InterlockedExchange(&job->state,AREAJ_QUEUED);
    if(queue(mgr,(void*)areaj_bg,job->jtm,cat,prio)<0) {InterlockedExchange(&job->state,AREAJ_FREE);return 0;}
    ++areaj_deferred;return 1;
}
/* The due job of the earliest request (tick, place), NULL when none is due at tick. */
static areaj_job *areaj_due(uint64_t tick) {
    areaj_job *best=NULL;
    for(unsigned i=0;i<AREAJ_DEFER_MAX;i++) {
        areaj_job *j=&areaj_jobs[i];
        if(InterlockedCompareExchange(&j->state,0,0)==AREAJ_FREE || j->release>tick) continue;
        if(!best || j->tick<best->tick || (j->tick==best->tick && j->ordinal<best->ordinal)) best=j;
    }
    return best;
}
/* Main thread, every gate tick of an admitted session (the MoveWorker joined): the jobs due at tick, in request order:
 * waited for, then their post made. 0: a job did not end in time (the gate stops). */
static int areaj_release(uint64_t tick,unsigned timeout_ms) {
    for(areaj_job *job;(job=areaj_due(tick))!=NULL;) {
        LARGE_INTEGER a,b,f;QueryPerformanceCounter(&a);QueryPerformanceFrequency(&f);
        const ULONGLONG started=GetTickCount64();int waited=0;
        while(InterlockedCompareExchange(&job->state,0,0)==AREAJ_QUEUED) {
            if(GetTickCount64()-started>timeout_ms) {areaj_defer_why="join_timeout";return 0;}
            waited=1;Sleep(waited && GetTickCount64()-started>2?1:0);
        }
        QueryPerformanceCounter(&b);
        const uint64_t us=waited && f.QuadPart?(uint64_t)((b.QuadPart-a.QuadPart)*1000000/f.QuadPart):0;
        if(waited) {++areaj_waits;areaj_wait_us+=us;if(us>areaj_wait_max_us) areaj_wait_max_us=us;}
        const int failed=InterlockedCompareExchange(&job->state,0,0)==AREAJ_FAILED;
        if(failed) InterlockedIncrement64(&areaj_failed);
        if(job->posted) {
            if(!failed) (areaj_post_test?areaj_post_test:(areaj_post_fn)(void*)(X4P(AREAJ_POST)))(job->sector,job->event,job->time);
            areaj_sector_release(job->sector);
        }
        {   areaj_row r;memset(&r,0,sizeof(r));
            r.tick=job->tick;r.release=job->release;r.done_tick=tick;r.hash=job->hash;r.ordinal=job->ordinal;r.us=job->us;
            r.wait_us=us>UINT32_MAX?UINT32_MAX:(uint32_t)us;r.posted=(uint8_t)job->posted;r.failed=(uint8_t)failed;
            memcpy(r.result,job->result,sizeof(r.result));
            const LONG64 at=areaj_row_head;
            if(at-areaj_row_tail<(LONG64)AREAJ_ROWS) {areaj_rows[at%AREAJ_ROWS]=r;InterlockedExchange64(&areaj_row_head,at+1);}
        }
        ++areaj_released;job->posted=0;job->sector=job->event=NULL;
        InterlockedExchange(&job->state,AREAJ_FREE);
    }
    return 1;
}
static unsigned areaj_in_flight(void) {
    unsigned n=0;for(unsigned i=0;i<AREAJ_DEFER_MAX;i++) n+=InterlockedCompareExchange(&areaj_jobs[i].state,0,0)!=AREAJ_FREE;return n;
}
/* A save at T, armed at now (every client alike): requests from T - AREAJ_WINDOW_BEFORE (or now + 1) to T run at once, and
 * every job in flight is released at the window's start. */
static void areaj_window_at(uint64_t T,uint64_t now) {
    if(!areaj_defer_on || !T || T<now) return;
    uint64_t from=T>AREAJ_WINDOW_BEFORE?T-AREAJ_WINDOW_BEFORE:1u;if(from<=now) from=now+1;
    if(areaj_win_to && areaj_win_to>=now) {if(areaj_win_from<from) from=areaj_win_from;if(areaj_win_to>T) T=areaj_win_to;}
    areaj_win_from=from;areaj_win_to=T;
    for(unsigned i=0;i<AREAJ_DEFER_MAX;i++)
        if(InterlockedCompareExchange(&areaj_jobs[i].state,0,0)!=AREAJ_FREE && areaj_jobs[i].release>from) areaj_jobs[i].release=from;
}
/* The next AREA_JOB_ROW (UI thread), 0 when none waits. */
static int areaj_row_next(char *out,size_t capacity) {
    const LONG64 tail=areaj_row_tail;
    if(tail>=InterlockedCompareExchange64(&areaj_row_head,0,0)) return 0;
    const areaj_row *r=&areaj_rows[tail%AREAJ_ROWS];
    int n=snprintf(out,capacity,"tick=%llu ordinal=%u release=%llu at=%llu us=%u wait_us=%u posted=%u failed=%u hash=%016llx q=",
                         (unsigned long long)r->tick,r->ordinal,(unsigned long long)r->release,(unsigned long long)r->done_tick,r->us,
                         r->wait_us,r->posted,r->failed,(unsigned long long)r->hash);
    for(unsigned i=0;i<sizeof(r->result) && n>0 && (size_t)n+2<capacity;i++) n+=snprintf(out+n,capacity-(size_t)n,"%02x",r->result[i]);
    InterlockedExchange64(&areaj_row_tail,tail+1);
    return n>0 && (size_t)n<capacity?n:0;
}
/* The body's post site through our page (a call: rcx, rdx, xmm2 as X4 passes them). */
static int areaj_post_install(void) {
    if(areaj_post_installed) return 1;
    if(!pnat_base) {areaj_defer_why="no_image";return 0;}
    int32_t rel=(int32_t)((intptr_t)(X4B(pnat_base,AREAJ_POST))-(intptr_t)(X4B(pnat_base,AREAJ_POST_SITE)+5));
    unsigned char original[5]={0xe8,0,0,0,0};memcpy(original+1,&rel,4);
    if(memcmp(X4B(pnat_base,AREAJ_POST_SITE),original,5)) {areaj_defer_why="post_site";return 0;}
    if(!areaj_page && !(areaj_page=pslot_alloc_page())) {areaj_defer_why="page";return 0;}
    const intptr_t d=(intptr_t)areaj_page-(intptr_t)(X4B(pnat_base,AREAJ_POST_SITE)+5);
    if(d<=INT32_MIN || d>=INT32_MAX) {areaj_defer_why="page_far";return 0;}
    DWORD old,ignored;
    if(!VirtualProtect(areaj_page,PVIEW_PAGE,PAGE_READWRITE,&old)) {areaj_defer_why="page_protect";return 0;}
    memset(areaj_page,0xcc,0x20);pview_abs_jump(areaj_page,(void*)areaj_post);
    if(!VirtualProtect(areaj_page,PVIEW_PAGE,PAGE_EXECUTE_READ,&ignored)) {areaj_defer_why="page_protect";return 0;}
    FlushInstructionCache(GetCurrentProcess(),areaj_page,PVIEW_PAGE);
    rel=(int32_t)d;areaj_post_patched[0]=0xe8;memcpy(areaj_post_patched+1,&rel,4);
    if(!pview_cas(AREAJ_POST_SITE,original,areaj_post_patched,5)) {areaj_defer_why="post_write";return 0;}
    areaj_post_installed=1;return 1;
}
static void areaj_post_uninstall(void) {
    if(!areaj_post_installed) return;
    int32_t rel=(int32_t)((intptr_t)(X4B(pnat_base,AREAJ_POST))-(intptr_t)(X4B(pnat_base,AREAJ_POST_SITE)+5));
    unsigned char original[5]={0xe8,0,0,0,0};memcpy(original+1,&rel,4);
    if(pview_cas(AREAJ_POST_SITE,areaj_post_patched,original,5)) areaj_post_installed=0;
}
/* gate.area_jobs_defer(on), after gate.area_jobs(1): 1 when the post site is ours (on) or deferral is off. */
static int areaj_defer_set(int on) {
    if(!on) {areaj_defer_on=0;return 1;}
    if(areaj_installed_count()!=(int)AREAJ_SITES || !areaj_post_install()) return 0;
    areaj_defer_on=1;return 1;
}
static int areaj_installed_count(void) {int n=0;for(unsigned i=0;i<AREAJ_SITES;i++) n+=areaj_sites[i].installed!=0;return n;}
/* gate.area_jobs(1), once the pilot modules know the game's image. 1: every site is in (or was). */
static int areaj_arm(void) {
    if(areaj_installed_count()==(int)AREAJ_SITES) return 1;
    if(!pnat_base) {areaj_why="no_image";return 0;}
    /* The slots' near page is made by whichever module needs it first (the first try, 16 Nov: the arming was refused). */
    if(!pslot_page && !(pslot_page=pslot_alloc_page())) {areaj_why="page";return 0;}
    areaj_why="-";
    for(unsigned i=0;i<AREAJ_SITES;i++) {
        areaj_site *s=&areaj_sites[i];
        if(s->installed) continue;
        if(!hash_ok(X4P(s->ask),s->ask_size,s->ask_sha) || !hash_ok(X4P(s->thunk),s->thunk_size,s->thunk_sha) ||
           !hash_ok(X4P(s->body),s->body_size,s->body_sha)) {areaj_why=areaj_pin_why[i];continue;}
        if(pres_site_install(s->site,AREAJ_QUEUE,s->stub,(void*)areaj_queue,s->patched)) s->installed=1;
        else areaj_why=areaj_site_why[i];
    }
    return areaj_installed_count()==(int)AREAJ_SITES;
}
static void areaj_restore(void) {
    areaj_defer_on=0;
    if(areaj_in_flight()) (void)areaj_release(UINT64_MAX,AREAJ_JOIN_MS);   /* what is in flight posts now, in request order */
    areaj_post_uninstall();
    for(unsigned i=0;i<AREAJ_SITES;i++)
        if(areaj_sites[i].installed && pres_site_uninstall(areaj_sites[i].site,AREAJ_QUEUE,areaj_sites[i].patched)) areaj_sites[i].installed=0;
}
static int areaj_status(char *out,size_t capacity) {
    return snprintf(out,capacity,"installed=%d/%u why=%s inlined=%lld/%lld/%lld forwarded=%lld failed=%lld defer=%d:%d:%s deferred=%llu "
                    "released=%llu in_flight=%u waits=%llu:%llu:%llu window=%llu:%llu:%llu full=%llu kept=%lld bg_failed=%lld",
                    areaj_installed_count(),AREAJ_SITES,areaj_why,
                    (long long)areaj_sites[0].inlined,(long long)areaj_sites[1].inlined,(long long)areaj_sites[2].inlined,
                    (long long)areaj_forwarded,(long long)areaj_failed,areaj_defer_on,areaj_post_installed,areaj_defer_why,
                    (unsigned long long)areaj_deferred,(unsigned long long)areaj_released,areaj_in_flight(),(unsigned long long)areaj_waits,
                    (unsigned long long)areaj_wait_us,(unsigned long long)areaj_wait_max_us,(unsigned long long)areaj_win_from,
                    (unsigned long long)areaj_win_to,(unsigned long long)areaj_window_inline,(unsigned long long)areaj_full,
                    (long long)areaj_posts_kept,(long long)areaj_bg_failed);
}
