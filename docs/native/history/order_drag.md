# Order drag: history

What was found, and why the code is the way it is. The module: `src/native/engine/presentation/ui/menus/order_drag.h`.
Newest last.

## 2026-12-06: why
In a hand test, dragging orders across the map was not right. In plain X4 the map's script writes the order's
place every frame and the map draws the order from there. In a session a write takes effect an input delay later
(0.29 s in that test), so the marker trailed the mouse.

## What X4 does (static analysis of 9.00)
The order location function (order definition, out list of components, out position, out radius, "a planned one",
the order as a script value) evaluates an order definition's `<location>`: the component it is at (a fly-to
order's sector), the place in it and a radius. It has five callers and no other reference: the map's drawing of an
order and its line, the map's focus on one, the map's mouse-over texts, and the UI exports GetNumOrderLocationData
and GetOrderLocationData. All of them are UI: no order script, no AI and nothing else of the simulation asks it.
Every caller names the order by the script value {0x11, order ID}.

## The hook
Its entry is ours (its first instruction moved to a trampoline). It returns X4's answer, and for the one order this
client's player is dragging, the component and the place under its mouse instead. The UI replay core names that
order every frame of the drag (the ship, the order's number in its queue as GetOrderLocationData counts it, 0 for
the default order, the component, the place) and until the place it sent has been applied, then takes it back.
Only an answer of X4's with a component is changed. If the function or its five calls do not match, the drag goes
without the hook and the core sends a place every 0.2 s instead. Restored at the stop.
