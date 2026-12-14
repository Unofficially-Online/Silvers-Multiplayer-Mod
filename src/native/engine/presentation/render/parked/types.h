/* Parked, part: X4's frame tick block it pins, the branch's distance in it, the limit and the stop reason
 * (the gate and the tests use them; both builds). */

#define PARK_PIN 0xfa3384u          /* FrameTick: publish, flip, destroy queue, release, draw, present */
#define PARK_PIN_SIZE 0x105u
#define PARK_PIN_SHA "825536b77cc392d6778abbf78535dbb8802b35cbd6a94e0c8920e9241dd0a40f"
#define PARK_BRANCH 0xc9u           /* 0xfa344d - PARK_PIN */
#define PARK_STRIDE_MAX 3600u
#define PARK_STOP_REASON 245u
