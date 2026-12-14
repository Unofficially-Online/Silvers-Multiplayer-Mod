/* Near solver: the X4 facts, limits and the place type the tests and core/gate.c use (both builds). */

/* X4 facts */
#define NSOLV_SITE 0xec92c0u
#define NSOLV_STEER X4_RVA_STEERING_FLIGHT_CONTROL_MODEL_STEP
#define NSOLV_STEER_SIZE 10109u
#define NSOLV_STEER_SHA "bff420d07fb655ff195560b395af5decc0ab5b2ecf9691481e578eb3282eb796"
#define NSOLV_AGENT_BLOCK 0xf80u

/* Ships */
#define NSOLV_SHIPS 16u
#define NSOLV_RING 32u
#define NSOLV_AHEAD 10u
#define NSOLV_KINDS 3u
typedef struct {
    void *volatile block;
    volatile LONG64 tick[2]; /* the step of states[0], [1]; 0 while one is written */
    osolv_state *states; /* after X4's call, by step, odd and even */
    struct {
        uint64_t tick;
        predict_pose pose;
    } poses[NSOLV_RING];
    struct {
        volatile LONG64 tick;
        predict_pose pose[NSOLV_KINDS];
    } ahead[NSOLV_RING]; /* made at tick */
} nsolv_ship;
