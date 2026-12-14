#ifndef GWIDE_OWN_PLATFORM
#define GWIDE_SCAN X4_RVA_GRAVIDAR_SCAN_SECTOR
#define GWIDE_SCAN_END X4_GRAVIDAR_SCAN_SECTOR_END
#define GWIDE_SITE 0x10b3cf1u      /* E8 -> GWIDE_APPLY with rcx = worker, rdx = group+0x20 */
#define GWIDE_APPLY 0x10b5410u     /* one list: slot 7 when due, the view flags, clear the sets */
#define GWIDE_APPLY_SIZE 0xa2u
/* scan up to the call */
#define GWIDE_HEAD_SHA "fe10e31b44ccd9f952273e360682eb255b0700e3a5ef5b93f51d5a35d8e1533c"
#define GWIDE_TAIL_SHA "9623e02e7227ac7908320e6bc55ee69f5ea106dc6631f92153d5e2604165418f" /* after the call */
#define GWIDE_APPLY_SHA "116607b743a7a7ed2c9e4cd7259ebda8b6b4754328bd699df484e786448e5d81"
#define GWIDE_WORKER X4_RVA_GRAVIDAR_INSTANCE
/* worker: sector entries {begin,end}, GWIDE_RECORD bytes each */
#define GWIDE_SECTORS X4_OFF_GRAVIDAR_SECTOR_LIST
#endif
#define GWIDE_RECORD X4_GRAVIDAR_SECTOR_ENTRY_SIZE
#define GWIDE_GROUP 0x58u
#define GWIDE_ENTRY X4_GRAVIDAR_SCAN_ENTRY_STRIDE
#define GWIDE_NEAR X4_OFF_GRAVIDAR_ZONE_GROUP_NEAR
#define GWIDE_WIDE X4_OFF_GRAVIDAR_ZONE_GROUP_WIDE
#define GWIDE_RECORDS_MAX 65536u
#define GWIDE_GROUPS_MAX 65536u
#define GWIDE_THUNK 992u
#define GWIDE_PENDING 1024u
#define GWIDE_STOP_REASON 150u
#ifndef GWIDE_OWN_PLATFORM
#define GWIDE_PUBLISH X4_RVA_GRAVIDAR_PUBLISH_RESULTS /* PublishResults: Update, buffer swap, kick the pass */
#define GWIDE_RUN X4_RVA_GRAVIDAR_RUN
#define GWIDE_LOWER_BOUND 0x10cae90u /* Update's group lookup: lower bound on the zone pointer */
#define GWIDE_LIST_LOCK X4_OFF_GRAVIDAR_SECTOR_LIST_LOCK /* worker: sector list lock (scan, Update) */
/* worker: ready lock; the kicked pass enters it at 0x10ae24c */
#define GWIDE_READY_LOCK X4_OFF_GRAVIDAR_READY_LOCK
#define GWIDE_READY X4_OFF_GRAVIDAR_IDLE
#endif
#define GWIDE_SORT_SECTORS 4096u
#define GWIDE_SORT_GROUPS 65536u
#define GWIDE_SORT_SCRATCH 4096u /* groups of one sector */
enum {
    GWIDE_MODE_OFF,
    GWIDE_MODE_WIDE,
    GWIDE_MODE_SORT
};
typedef void (*gwide_apply_fn)(void *, void *);
typedef void (*gwide_publish_fn)(void *, unsigned char);

typedef struct {
    uintptr_t record, begin, end;
    uint64_t zones;
    uint32_t first, count;
} gwide_sorted_t;

#define GWIDE_PLANS 8192u
#define GWIDE_PLAN_POOL 131072u
typedef struct {
    uint32_t first, cap, n, moved, unnamed;
    uint64_t generation;
} gwide_plan_t;
