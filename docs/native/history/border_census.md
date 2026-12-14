# Border census: history

What was found, and why the code is the way it is. The module: `src/native/engine/diagnostics/census/border_census.h`
(native_gate_border_census, an excluded diagnostic).

## The question (6 Dec 2026)

Part of the work on containing a desync: if each sector's simulation could run on its own and talk to other sectors
only by messages, a difference in one sector would stay there. The census counts how often scripts reach across a
sector border inside a step. Every script scope that the keyed script RNG sees on the simulation thread (an AI
script run or its event handler, an MD cue's event or check) is sorted by who caused it and where both are:

- `ai_same`, `ai_other`: a script's event handler that runs at once inside another ship's or person's script, both
  in one sector or in two (a write that crosses a border inside a step).
- `ai_none`: the same, one of them in no sector (a highway, a ship without a zone).
- `md_ai`, `ai_md`, `md_md`: MD inside a script's run, a script inside MD's, MD inside MD's (MD belongs to no sector).
- `ev_same`, `ev_other`: a script's event handler that X4 itself runs (a delivered event), the event's first object
  in the handler's sector or in another (a message that crosses a border).
- `ev_none`, `ev_md`: no object or no sector; an MD cue's.
- `run`: a script's own timed run.

The kinds that cross are also counted per pair, by the event's keyword and both scripts' names. A script's sector is
found by walking its entity's parents up to the first `U::Sector`. An event's first object is looked up through
X4's registry Find when the event's first value is a component (type 0xa). The census is read only: it writes and
draws nothing, and the only X4 function it calls is that Find, for its own lookup.

No result of a run is recorded in the repository: the commit that added it only names "a count of what crosses a
sector border".
