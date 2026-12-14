# HUD boxes: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/hud_boxes.h`. Newest last.

## 1 Dec: boxes at the step rate

On 0.24 the ship icons, and mainly the square boxes around them, were asked to move at more than 30 frames a second,
especially when a ship moves or turns. The boxes are the target system's (ui/core/lua/targetsystem.lua, in its own
Anark Lua state): its onUpdate runs in VBI slot 6 once a step and places every connected target element at its
target's projection (getTargetElementPosition: GetUIElementRectangleScreenPosition for a box,
GetUIElementScreenPosition for an icon; updateElementPosition / updateRectangleElements: the Anark elements' position
attributes). The midstep frame and the render-only frames run slot 10 only, so between two steps every box stayed
where the step put it while the ships it frames, and the camera, moved on in the picture (own_predict_hud only chooses
the camera that one placement uses).

The fix: in every slot 10 call (pres_render_call: inside the presentation scope when there is one, with the drawn
poses and the camera in place, right before X4's own slot 10), the gate calls X4LAN_BOXES in the target system's
environment. Each connected target element on screen goes to its target's projection in that frame and its box corners
to that frame's box size (K.hud_boxes_chunk, native_gate_ui_replay_core.lua). The same call measures, for the biggest
box on screen (the nearest large ship), the change of its screen motion from one frame to the next: jitter=n/rms/max
in screen units, the stutter of a nearby ship against the turning camera. Only the position attributes the script
itself sets every step; no state, mode, slide, relation or text. Nothing the simulation reads: the projections read
the view caches and the camera bank, and the Anark attributes are the HUD's.

Finding the state: the getElapsedTime hook (player_colours; the first call of the script's onUpdate) passes its caller
here. A caller whose environment is a target system's (config.relationColor is a table) and which has an upvalue named
'private' holding the target element list is the onUpdate: that table goes into the environment as X4LAN_BOX_PRIVATE,
the chunk runs there once, and X4LAN_BOXES is kept in the Lua registry. Every later getElapsedTime call of that Lua
state notes the step it was seen in. A frame calls it only on the UI thread, while UI reloads are held (ui_reload_hold)
and while the state was seen in this or the last step. A chunk or a call that fails turns the module off for the
session (why=chunk / why=call; X4's own placement once a step stays). Status links=up/down/back counts the objects that
got a target element, lost theirs, and got it back within 60 calls (a measurement of icons that pop).

## 3 Dec: the state's end

Held reloads are not the only end of that Lua state. X4 makes every Anark Lua state with luaL_newstate and ends it with
lua_close (its one call, 0x13a003f, beside getElapsedTime's module), and leaving the game (the Escape menu's Exit to
main menu or Quit: QuitModule / QuitGame, then the menu's cleanup asks Unpause) ends the target system's presentation
and its state while frames still run. On 0.25.2 a player 2 leaving the game saw 'Unpause blocked', then the next
frame's hbox_frame called lua_gettop on the closed state's unmapped memory and X4 ended with an access violation
(lua51_64.dll+0x4c3b0, under hbox_frame and pres_render_call, outside any presentation scope: no handler).

So the injection also leaves a sentinel in the state's registry (HBOX_SENTINEL): a userdata whose metatable's __gc
forgets the state (hbox_L, the reference) when the generation it carries is the current one. lua_close runs every such
finalizer before it frees anything, on the thread that closes it (X4's UI thread, the frames' own). A later injection
(a new arm in the same state) replaces it, and the old one's __gc, whenever it runs, is not the current generation.
The gate is pinned in the process (start_gate), so the finalizer's code outlives every state. Status closed= counts the
states that ended under the module. Before every call the frame also reads the state's head (read_local): a state gone
without its finalizer (never seen) turns the module off (why=gone) instead of a call into freed memory.

## 6 Dec: the picture

The ship moved smoothly and its box did not. Until then the positions set here never reached the picture. An Anark
attribute is drawn only after the scene's update (Anark::CScene slot 5, 0x13aa510: the presentation's dirty elements
into the scene's nodes, then the walk that gives every node its matrix and fills the draw lists), which X4 runs in slot
6 only, after the scripts; slot 10 draws the lists. What slot 10 set waited on the dirty list, and the next slot 6
cleared that list before its scripts ran: every box was drawn where the step's script had put it, in all its frames.

So after the call the target system's own scene is updated once more by X4's function (hbox_commit; X4's UI itself
runs it up to three times in a step). The scene: CUIController (slot 6's object) +0x10 the Anark controller, its +0x10
the gameface, +0x5b8 the scene manager, +0x28/+0x38 the scenes; a scene's +8 is its presentation, which the Lua state
keeps in registry[1]. Without the scene, or with its update faulting (why=commit), nothing is set: X4's placement once a
step stays.

And the camera: the projections take X4's view matrix of the target's zone from the player camera's cache (camera
+0x8e0), which only the frame's start empties (0x97a160). In a step's own frame the slots before slot 10 have filled it
with their camera, not the one drawn: it is emptied here too, so the boxes (and what slot 10 draws through that cache)
take the drawn camera; in a frame between two steps it is empty already.

Status: commits=, commit_us=mean/max, blocks= (the cache emptied), gap=n/mean/max/over (how far the step's placement,
what was drawn until 6 Dec, is off the biggest box's projection in each frame), drawn=mean/max (how far the drawn node
is).
