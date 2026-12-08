# Nav search: history

The module: `determinism/navigation/nav_search.h` (before the move `lockstep_nav_search.h`). Newest last.

## 2026-11-27: a search's result depended on its PC's speed
X4 9.00's nav graph search runs its A* loop (the loop's only caller is the search, at one call). The loop reads
QueryPerformanceCounter once at its start (into `[rsp+0x30]` and rbx) and then before every node it takes from the
open set. When its limit argument (`[rbp+0x1c8]`, a double) is above -0.9999 and (now - start) times X4's seconds per
counter tick is above the limit, it gives up: the result is -1.0, no path, as when the open set runs empty. Every
caller passes a limit: the steering model's dock path job (three calls, 0.1 s, radii r, r/2, r/3), the route
calculator (0.1 s), and four more functions (0.1 s each, one of them 0.01 s). So whether a search finds a path
depended on how fast its PC ran it: in a busy wharf test, 56 dock path jobs ran into the limit at all three radii,
300 ms each on the calculator thread inside the phase's drain (one spike a job), and a search that ends near its
limit finds a path on one PC and none on another.

'steps': the two counter reads go to functions of ours (the two calls' 32-bit displacement, `call [rip+disp32]`, now
points at a slot on our page; the instructions keep their length, so a thread inside one returns to X4's code either
way). The start resets the thread's step count and sets its budget from the limit: limit x rate steps (rate: steps a
second of limit, `native_gate_nav_search_rate`, default NAVS_RATE). Every step counts one and answers "no time passed"
while the count is within the budget, "an age past every limit" once it is beyond: X4's own comparison then gives up
exactly as at its time limit, after the same number of nodes on every PC. 'observe' keeps X4's clock and counts (the
rows show the steps at an X4 time-out).

`native_gate_nav_search_watch = {from, to}` adds a NAV_SEARCH row per search in the window: the search's entry (7
bytes, no RIP-relative operand) jumps to a wrapper of ours that knows the caller (its return address) and the result.

Pins: both functions whole (through the original-byte view: the exact-reciprocal sites inside them are other modules'
patches), every site's bytes, the ten call sites of the six callers and their limit constants, X4's seconds per tick
read positive at the arm. Fail closed: any other build arms nothing; a site changed at a gate tick stops the gate
(NAVS_STOP_REASON). The page stays after the restore, because a thread may be inside it.

## 2026-11-27: the budget
100,000 steps a second of limit: 10,000 for the 0.1 s callers and 1,000 for the 0.01 s one. In three two-client test
runs (a busy wharf, a large battle, a 22 v 22 fight), of 3,485 searches that found a path the largest took 1,044 steps
(p99 241 / 314 / 54), the 0.01 s caller's largest 31; searches that ran out of graph took up to 43,787 steps (no path
either way); X4's 0.1 s clock stopped four searches after 176,131 to 189,583 steps, at about two steps a microsecond,
after a different count on each client. So the budget is about ten times the largest successful search and about
eighteen times below an X4 time-out on a fast PC: no search that finds a path in X4 stops by it, and a search that
would not end costs some 5 ms instead of 100.

## Since: a session default (Windows gate); the play overlay turns it off for mixed sessions (no Linux twin).
## 2026-12-02: both X4 builds; the rel32 targets map through the build table.
