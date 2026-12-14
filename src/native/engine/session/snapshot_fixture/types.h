/* Snapshot fixture, part: lookup callback, actor record and views. */

typedef void *(*snapshot_find_fn)(void *, uint64_t, unsigned);
typedef struct {
    uint64_t saved, runtime;
    void *object;
    unsigned imports, enrolled;
    nav_sample first_nav;
} snapshot_fixture_actor;

/* What the gate binds for a fixture actor: its view (How it works). */
enum {
    SNAPSHOT_VIEW_UNSET,
    SNAPSHOT_VIEW_NAV,
    SNAPSHOT_VIEW_DRIFT,
    SNAPSHOT_VIEW_BARE,
    SNAPSHOT_VIEW_OTHER,
    SNAPSHOT_VIEW_LOST,
    SNAPSHOT_VIEWS
};
#define SNAPSHOT_NAV_VTABLE 0x2c51158u    /* U::NavigationController */
#define SNAPSHOT_DRIFT_VTABLE 0x2c3f5f0u  /* U::LinearDecelerationController (WRECK_LDC_VTABLE) */
