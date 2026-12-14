# Input times: history

The module: `players/input/input_times.h`. Newest last.

## 6 Dec: the INPUT_TIMES row

Added to see where an own input's latency goes. Per capture tick c, on this client:
- keys: X4's dispatch of the frame's first control event (VBI slot 4), only of ticks that have one;
- mouse: the steering cursor read (`0xd88a10`, the canonical update);
- capture: the record built (slot 6); send: the report that carries it handed to the socket;
- permit: its permit came back (every player's input of c is here);
- start: the step it applies in starts; apply: its replay in that step.

A key press also waits for the next keys mark on top of these: between 0 and one capture period, half of it on
average. `permit_start` is the time inputs wait for their step; 0 means the step waited for them.
The same day the histograms were widened to 800 ms (they had been shorter and clipped).
