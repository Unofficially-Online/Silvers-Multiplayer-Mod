/* Engine event, part: the X4 facts it uses, its limits and the removal's type; it defines no variable and no
 * function. Included first by engine_event.h. */

/* call 0x99a870 in NavigationController ClearOwner */
#define EEV_SITE X4_RVA_NAVIGATION_CONTROLLER_CLEAR_OWNER_REMOVE_EVENTS_CALL
#define EEV_CLEAR_OWNER X4_RVA_NAVIGATION_CONTROLLER_CLEAR_OWNER /* NavigationController ClearOwner */
/* a new controller built from the old one at a handover */
#define EEV_TRANSFER X4_RVA_NAVIGATION_CONTROLLER_CONSTRUCT_FROM
/* (source, int type, double before; -1: all) */
#define EEV_REMOVE X4_RVA_EVENT_SOURCE_CANCEL_PENDING_EVENTS
#define EEV_POST X4_RVA_EVENT_SOURCE_POST_EVENT /* EventSource::PostEvent(source, event, time, immediate) */
/* U::UpdateEngineParametersEvent's vtable; 0x18 bytes */
#define EEV_EVENT X4_RVA_UPDATE_ENGINE_PARAMETERS_EVENT_VTABLE
#define EEV_MANAGER X4_RVA_PATHING_MANAGER_INSTANCE /* the pathing manager */
#define EEV_TREE X4_OFF_PATHING_MANAGER_AGENTS       /* the manager's tree of pathing agents by ship ID */
#define EEV_AGENT_SHIP X4_OFF_NAVIGATION_AGENT_COMPONENT /* a pathing agent's ship */
/* a NavigationController, a PlayerController too */
#define EEV_CONTROLLER_CLASS X4_NAVIGATION_CONTROLLER_CLASS_NAVIGATION_CONTROLLER
/* a controller's byte: the pathing agent is its own */
#define EEV_OWNS_AGENT X4_OFF_NAVIGATION_CONTROLLER_OWNS_AGENT
#define EEV_REPAIR_AFTER 30u /* ticks behind the window's take */
#define EEV_PERIOD 9000u /* ticks between two passes (5 min at 30 a second) */
#define EEV_DUE 1.0 /* seconds */
#define EEV_NODES_MAX 200000u
#define EEV_EVENTS_MAX 4096u
#define EEV_STUB 17u
typedef void (*eev_remove_fn)(void *source, int type, double before);
