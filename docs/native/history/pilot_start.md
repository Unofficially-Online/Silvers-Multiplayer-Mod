# Pilot start: history

The module: `players/slots/pilot_start.h`. Newest last.

## 6 Dec: every player resumes where it was saved

A save must resume every player exactly where it was. Live, player 2 saved out in its suit sat in its fighter again
with the suit left floating, and saved standing in the ship it had claimed it sat in its fighter again.

- suit: the slot's hull is the saved suit itself (the launcher's milestone writes it so), so its first seat is in
  it, at the suit's saved place. Left to say: the slot is out in its suit (out 2) and which ship it left (the way home
  and the board need it; the saved ID, reversed). Event "suited", as after an airlock: its oxygen and its HUD.
- foot: the slot's hull is its own ship. Its first seat there is untaken, as the suit's board makes it (no
  controller, the ship's NPC pilot keeps its chair, the bodies leave it alone). Once the window is open it stands up
  without X4's placement and is put into the saved room at the saved place, as the board does it (pilot_teleport):
  the upward pointer, the walk room, X4's own room handler `0x55d2a0`. Event "board". It waits two ticks into the
  window, because the walking hook is live only from then.
- post (the same day): at a secondary post aboard another ship of its faction, it is put on foot in that ship's room
  as above, then at the post in the same step, as its seat click does. Its own ship stays its ship. A ship it may not
  sit in any more, or a post this X4 does not have: it stands there.

What the save named may be gone (the room, or the hull is no suit): the slot keeps its seat, event "nostart". A
joiner takes what is still pending from its join package (pilot_join_modules, m5).

## 7 Dec: the player was not in the universe while it walked

A player standing in a station from a save was not in the universe for X4: MD's distanceto failed at every step and
GetNPCBlackboard said it did not exist. A seat that is taken gets the "in the universe" mark (Component `+0xd1`) with
its body; this seat had none. The start now marks the player as placed before the room handler's events.
