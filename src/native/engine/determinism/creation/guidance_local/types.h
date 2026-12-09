/* Guidance local, part: X4's code it pins and what its rules answer; it defines no variable and no function.
 * Included first by guidance_local.h, and by guidance_local/rust.h when the module is Rust. */

/* ---- X4's code (9.00 addresses; the build table maps later builds) ---- */

#define GLOCAL_ROUTE_FN 0xa32f80u      /* the map's and the mission manager's guidance route */
#define GLOCAL_ROUTE_SIZE 0x68u
#define GLOCAL_ROUTE_CALL 0xa32fdeu    /* E8 -> the galaxy route search */
#define GLOCAL_ROUTE_RET 0xa32fe3u     /* its return address: what the route rule looks for in a stack */
#define GLOCAL_ROUTE_SEARCH 0x5c97e0u
#define GLOCAL_ROUTE_SHA "7ef4f74e074b8fe9fb28f891c48ef7c7bdb1f02628109bd2adada0d72920288b"

/* What the rules answer. */
enum {
    GLOCAL_NONE = 0,
    GLOCAL_MD = 1,
    GLOCAL_ROUTE = 2
};
