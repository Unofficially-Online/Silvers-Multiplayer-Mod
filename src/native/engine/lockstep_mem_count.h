/* Read-only memory counters (gate.memory_status; the probe writes them as a MEMORY row once a game minute).
 *
 * A long session's X4 grows (2 Dec: 10.5 -> 14.3 GB private over 51,000 ticks of a 4-client session), and the
 * question is how much of it is the mod's own. The row names the process's figures and the gate's own part:
 *   private= ws= peak_ws=   the process (K32GetProcessMemoryInfo: PrivateUsage, WorkingSetSize, PeakWorkingSetSize)
 *   heap= heap_n=           the gate's live CRT heap bytes (_msize of every block it holds) and block count
 *   heap_in= heap_out=      bytes the gate has asked for / given back since the DLL loaded
 *   virtual= virtual_n=     bytes the gate's VirtualAlloc calls committed less those it released, and its live regions
 * Every malloc/calloc/realloc/free and VirtualAlloc/VirtualFree written in the gate's sources goes through a counting
 * wrapper: the macros below, defined after the system headers, so the gate's translation unit calls the wrappers and the
 * wrappers call the same functions with the same arguments. A commit of pages already committed (the macro arena's
 * 0x200-byte slots, several on one page) counts each call: virtual= is what the gate asked for, an upper bound of what
 * it holds. Nothing reads these counters but the status: no simulation state, no digest, no order changes. */
#ifndef LOCKSTEP_MEM_COUNT_H
#define LOCKSTEP_MEM_COUNT_H
#include <stdlib.h>
#include <malloc.h>
#include <psapi.h>

static volatile LONG64 memc_heap_live,memc_heap_blocks,memc_heap_in,memc_heap_out,memc_virtual_live,memc_virtual_regions;

static void memc_heap_add(void *p) {
    if(!p) return;
    const LONG64 n=(LONG64)_msize(p);
    InterlockedExchangeAdd64(&memc_heap_live,n);InterlockedExchangeAdd64(&memc_heap_in,n);InterlockedIncrement64(&memc_heap_blocks);
}
static void memc_heap_sub(void *p) {
    if(!p) return;
    const LONG64 n=(LONG64)_msize(p);
    InterlockedExchangeAdd64(&memc_heap_live,-n);InterlockedExchangeAdd64(&memc_heap_out,n);InterlockedDecrement64(&memc_heap_blocks);
}
static void *memc_malloc(size_t n) {void *p=(malloc)(n);memc_heap_add(p);return p;}
static void *memc_calloc(size_t n,size_t size) {void *p=(calloc)(n,size);memc_heap_add(p);return p;}
static void memc_free(void *p) {memc_heap_sub(p);(free)(p);}
static void *memc_realloc(void *p,size_t n) {
    const size_t before=p?_msize(p):0;
    void *q=(realloc)(p,n);
    if(q) {                                   /* moved or resized: the old block is gone, the new one held */
        const LONG64 after=(LONG64)_msize(q);
        InterlockedExchangeAdd64(&memc_heap_live,after-(LONG64)before);
        InterlockedExchangeAdd64(&memc_heap_in,after);InterlockedExchangeAdd64(&memc_heap_out,(LONG64)before);
        if(!p) InterlockedIncrement64(&memc_heap_blocks);
    } else if(p && !n) {                      /* realloc(p,0) freed p */
        InterlockedExchangeAdd64(&memc_heap_live,-(LONG64)before);InterlockedExchangeAdd64(&memc_heap_out,(LONG64)before);
        InterlockedDecrement64(&memc_heap_blocks);
    }
    return q;
}
/* The committed bytes of the allocation that starts at base (its regions up to the next allocation). */
static SIZE_T memc_committed(void *base) {
    SIZE_T total=0;unsigned char *at=(unsigned char*)base;MEMORY_BASIC_INFORMATION m;
    while(VirtualQuery(at,&m,sizeof(m))==sizeof(m) && m.AllocationBase==base) {
        if(m.State==MEM_COMMIT) total+=m.RegionSize;
        at=(unsigned char*)m.BaseAddress+m.RegionSize;
    }
    return total;
}
static LPVOID WINAPI memc_virtual_alloc(LPVOID at,SIZE_T size,DWORD type,DWORD protect) {
    LPVOID p=(VirtualAlloc)(at,size,type,protect);
    if(p && (type&MEM_COMMIT)) {
        InterlockedExchangeAdd64(&memc_virtual_live,(LONG64)((size+0xfffu)&~(SIZE_T)0xfffu));
        if(type&MEM_RESERVE) InterlockedIncrement64(&memc_virtual_regions);
    } else if(p && (type&MEM_RESERVE)) InterlockedIncrement64(&memc_virtual_regions);
    return p;
}
static BOOL WINAPI memc_virtual_free(LPVOID at,SIZE_T size,DWORD type) {
    SIZE_T gone=0;
    if(at && (type&MEM_RELEASE)) gone=memc_committed(at);
    else if(at && (type&MEM_DECOMMIT)) gone=(size+0xfffu)&~(SIZE_T)0xfffu;
    const BOOL ok=(VirtualFree)(at,size,type);
    if(ok) {
        InterlockedExchangeAdd64(&memc_virtual_live,-(LONG64)gone);
        if(type&MEM_RELEASE) InterlockedDecrement64(&memc_virtual_regions);
    }
    return ok;
}
typedef BOOL (WINAPI *memc_counters_fn)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
static int memory_status(char *out,size_t capacity) {
    static memc_counters_fn counters;
    if(!counters) counters=(memc_counters_fn)(void(*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");
    PROCESS_MEMORY_COUNTERS_EX m;memset(&m,0,sizeof(m));m.cb=sizeof(m);
    const int got=counters && counters(GetCurrentProcess(),(PPROCESS_MEMORY_COUNTERS)&m,sizeof(m));
    int n=snprintf(out,capacity,"private=%llu ws=%llu peak_ws=%llu heap=%lld heap_n=%lld heap_in=%lld heap_out=%lld virtual=%lld virtual_n=%lld%s",
        (unsigned long long)(got?m.PrivateUsage:0),(unsigned long long)(got?m.WorkingSetSize:0),(unsigned long long)(got?m.PeakWorkingSetSize:0),
        (long long)memc_heap_live,(long long)memc_heap_blocks,(long long)memc_heap_in,(long long)memc_heap_out,
        (long long)memc_virtual_live,(long long)memc_virtual_regions,got?"":" process=unread");
    return n>0 && (size_t)n<capacity?n:0;
}
#define malloc(n) memc_malloc(n)
#define calloc(n,size) memc_calloc(n,size)
#define realloc(p,n) memc_realloc(p,n)
#define free(p) memc_free(p)
#define VirtualAlloc(at,size,type,protect) memc_virtual_alloc(at,size,type,protect)
#define VirtualFree(at,size,type) memc_virtual_free(at,size,type)
#endif
