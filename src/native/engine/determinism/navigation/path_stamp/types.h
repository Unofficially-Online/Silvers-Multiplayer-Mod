/* Path stamp, types part (included first by path_stamp.h and by rust.h): X4 facts the tests read,
 * the kinds and the modes (path_parallel_lua.h arms with PSTAMP_ON / PSTAMP_CHECK). */

/* ---- X4 facts ---- */

/* into RefreshFromPathingState (pinned whole): movsd xmm0,[rip+d], the waypoint time's limit */
#define PSTAMP_LIMIT_AT 0xa6u
#define PSTAMP_POST 0xea35e0u /* PostTransitionEvents(owner, entry) */
#define PSTAMP_POST_SIZE 1319u
#define PSTAMP_POST_SHA "55ee34c5ef450f0f308b7c55a920eb84e65c03d6c5f8c84b0079d914eaec691c"
#define PSTAMP_CONTROLLER 0xd0u /* 'check': the controller's bytes compared around X4's refresh */

/* ---- Kinds, modes and state ---- */

enum {
    PSTAMP_PLAIN,
    PSTAMP_CURRENT,
    PSTAMP_STALE,
    PSTAMP_EVENT
};
enum {
    PSTAMP_ON = 1,
    PSTAMP_CHECK = 2
};
