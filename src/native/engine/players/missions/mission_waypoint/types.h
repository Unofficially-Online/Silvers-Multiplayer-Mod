/* Mission waypoint, part: the record's layout, the refresh period and the slots' table length (this module's
 * test reads them; both builds). */

#define AMW_ENTRY_TARGETS 0x2c0u   /* a mission entry's targets, the update's source */
#define AMW_RECORD_WAYPOINT 0x120u /* the waypoint's ID in a guidance record */
#define AMW_RECORD_BYTES 0x400u    /* our record: X4's update keeps its copy in a smaller frame */
#define AMW_PERIOD 30u             /* ticks between two refreshes of a slot (X4's own timer: 150) */
#define AMW_PHASE 7u
#define AMW_SLOTS (PILOT_SLOTS + 1u) /* the per-slot tables: index 1..PILOT_SLOTS */
typedef void *(*amw_record_fn)(void *manager);
typedef void (*amw_copy_fn)(void *destination, const void *source);
typedef void (*amw_record_op)(void *record);
