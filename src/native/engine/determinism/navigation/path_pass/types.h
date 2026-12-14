/* Path pass, part: X4 facts and function types (the C module and its Rust shell share them). */

/* ---- X4 facts ---- */

#define PPASS_CALL 0xeac0ddu /* Run: e8 rel32, call RunPass(manager) */
#define PPASS_RUNPASS X4_RVA_PATHING_MANAGER_RUN_PASS
#define PPASS_SYNC_AGENT X4_RVA_NAVIGATION_AGENT_QUEUE_WAYPOINT_EVENTS /* (agent, list) */
#define PPASS_ASSIGN 0xeaf2b0u /* AssignAgentToBatch(manager, agent) */
#define PPASS_LIST_CLEAR 0xf16790u /* (list) */
#define PPASS_TLS_INIT X4_RVA_THREAD_STATE_INIT
#define PPASS_WRITE_BANK X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_WRITE
/* a new tempzone waits: RunPass clears the slot when its zone (the next word) is in its sector */
#define PPASS_SLOT X4_RVA_ZONE_TEMP_PENDING_FLAG
/* 0 with the flag set: determinism/navigation/tempzone_order.h parks the slot so for every pass */
#define PPASS_SLOT_ZONE X4_RVA_ZONE_TEMP_PENDING_ZONE
#define PPASS_M_LOCK 0x40u /* manager: {LONG readers; CRITICAL_SECTION +8; HANDLE event +0x30} */
/* the map's header; the leftmost node +0x20, the size +0x28 */
#define PPASS_M_MAP X4_OFF_PATHING_MANAGER_AGENTS
#define PPASS_M_NEW X4_OFF_PATHING_MANAGER_NEW_AGENTS /* the new agents' list {size, sentinel} */
#define PPASS_MODEL X4_OFF_NAVIGATION_AGENT_FLIGHT_MODEL
#define PPASS_STRIDE X4_PATHING_STATE_BANK_SIZE
#define PPASS_COUNT_AT X4_OFF_NAVIGATION_AGENT_BANK_PATH_POINT_COUNT
/* a path entry's bytes (the two vectors +0x6a8, +0x6c0) */
#define PPASS_ENTRY X4_NAVIGATION_AGENT_PATH_ENTRY_SIZE
#define PPASS_EVENTS 4096u
typedef void (*ppass_fn)(void *manager);
typedef void (*ppass_agent_fn)(void *agent, void *list);
