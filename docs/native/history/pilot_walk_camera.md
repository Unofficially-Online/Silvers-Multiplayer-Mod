# Walk camera: history

What was found, and why the code is the way it is. The module: `players/camera/pilot_walk_camera.h`, a part of the
presentation scope (`players/slots/pilot_present.h`). Windows gate. Newest last.

## What X4 does for its own player (pinned 9.00)

The player camera (universe +0x3d0) hangs on X4's player (camera +0x770) and keeps a chain of movement controllers at
camera +0x20 (each link's next at +0x80; 0x9828a0 unlinks one). A seated player's chain holds two:

| Link | Class | Vtable | Pushed by | Taken off by |
|---|---|---|---|---|
| U::UIAnchorCameraMovementController | 0xc | 0x2b34cb0 | the sit-down, with the seat's UI anchor (0x7173f0 / 0x717a90) | the stand-up (0x7176f0 / 0x717c30 via 0x9828a0) |
| U::CockpitHeadCameraMovementController | 7 | 0x2bae898 | its PlayerController (0xd895a0) | the PlayerController's end (0xd84730 -> 0xd89840) |

So a walking player has no camera chain. Camera::GetOffset (0x97a300) composes the camera from its anchor's pose and
then, only when the chain is not empty and 0xd7d2e0 says the player is not seated (a control position, or an
AnimationCameraController, class 6, on the chain: 0x70eaa0), adds the chain's pose and the camera's own offset
(+0x590). Seated: never; walking: no chain. Either way the camera is the player's own pose, and the HUD's anchor scene
(UIAnchorController, 0x574ef0: walking, GetOffset relative to the player) publishes the identity: the HUD sits on the
eye. The camera's zoom (0x97c140; the FOV the refill 0x979ce0 writes to +0x878) reads the chain too.

## 24 Nov 2026: the walking UI twice its size

On client k (k = 2..N) X4's player is slot 1's, seated in slot 1's ship, so the camera keeps slot 1's chain while slot
k walks. In the presentation scope X4's player has slot k's control position, none, so 0xd7d2e0 answers "walking" and
GetOffset applies slot 1's chain: slot 1's seat UI anchor and its head on top of slot k's eye (pilot_eye stage
"walk"). The camera left the eye while the HUD's anchor stayed on it, so every world-space presentation of the walking
UI (the crosshair and its interaction text, the target monitor, the dialog menu of a conversation or the transporter)
was drawn from a camera in front of it: much too large and cut off at the screen's edges. Reported with player 2
standing in a fighter's cockpit ("Take Command of Ship", the target monitor and the travel prompt about twice their
size); seated and in the suit X4's seated path skips the chain and all was right. The menus and the map on foot hang on
the same anchor about 0.4 m in front of the eye.

Read live with ReadProcessMemory (player 2 of a two-player session, slot 1 seated in the start's scout): the chain was
the CockpitHead link, then the UIAnchorCamera link with slot 1's seat anchor (0, -0.038, -0.149), the scout's
con_uianchor. Player 2 standing in its fighter: the walking HUD at about half size, the map on foot 1796 px wide where
seated it is 2515 (2560x1440 window). With a fighter as slot 1 the anchor sits in front of the eye instead (0.238 m),
and the walking UI came out about twice its size.

Fix: in the presentation scope while this client's own slot walks (eye stage "walk"), the camera's chain is empty, as
X4's stand-up leaves it, when every link is one of those two classes: one compare-and-swap of camera +0x20 at the
scope's entry and one back at its exit. A link of another class (a cutscene's AnimationCameraController) leaves the
chain as it is (counted `other=`). X4's chain is never unlinked or freed, nothing outside the scope sees the change,
and the simulation never runs in it. Live: the walking HUD at its seated size, the map on foot 2515 px wide.

## 24 Nov: the seated UI gliding with the head movement

X4 moves a seated player's head with the chain's class 7 link: the CockpitHead controller pushes it back 2 cm in
travel mode, eases it back in about a second when a menu opens or travel ends, and leans it with the ship's moves.
0xd83220 (from the FirstPersonController's update while seated) takes the head's offset from the camera: its +0x590,
then the chain's pose (slot 6 of the first link). The player's pose, and so the eye and the camera, carry it, and the
HUD's anchor scene answers its inverse (0x574ef0, seated: the seat's UI anchor relative to the player): the HUD stays at
the seat while the eye moves. Read as player 1 in travel: the head link (0, 0, -0.02), the FPC's head offset (+0x2a0)
the scout's seat plus that, the scene (0, 0, +0.02); the radar 398 -> 394 px, the map's buttons unchanged.

On client k the eye module presents slot k at its seat without head movement (pilot_eye stage "seat": the FPC and the
head controller are slot 1's), and the scene's published pose in the scope is the identity; but the chain on X4's
camera kept its head link, and X4 still put that link's push on the world-space UI, not on the eye: the UI moved toward
the eye. Read as player 2 in travel with the map open: the first-run dialog's "No" 418 px (394 at rest), the HUD's
mission bar 626 px (590) and shifted toward the corner; every change of the push showed as the UI gliding (travel on
and off, a sector crossed in travel, the map or a mission menu opening). Holding the head link's translation at 0 from
outside put the HUD back; the published scene held at the identity did not. With the head link off the chain in the
scope: 394 under the same push, and 418 with it on again.

Fix: in the scope, while this client's own slot sits and the eye presents its seat (stage "seat"), the chain starts at
the head link's next link (camera +0x20 = that link; one compare-and-swap each way, no link written), so the UI stays at
the seat where the eye is. A head link that is not the first takes the whole chain off (GetOffset skips a seated
player's chain anyway); no head link: nothing to do; another class on the chain (a zoom, a cutscene) is left as it is.
The eye with X4's head movement (`peye_own_seat` 0) keeps X4's chain.

## 29 Nov: the UI turning with slot 1's shots (camera shake)

An effect with a shake element (EffectObject's maker at 0xd651b9: 0xb0 bytes, U::ShakingCameraMovementController,
vtable 0x2bae680) puts a shaking link on X4's camera chain, and the effects of slot 1's shots and hits are made near view
point 1 on every client (region_camera, the effects' camera). On client k that link made the chain "other": the scope
left it whole, head link and shake, and both landed on the world-space UI while slot 1 fired. In the three-client release
check's HUD fight, clients 2 and 3 in another sector saw their whole UI turn by about 9 degrees of yaw for as long as
slot 1's trigger was held on a target, with `other=` rising exactly then; nothing with fire off, the trigger held at
nothing, or slot 1 only shot at, and all render-only frames, predictions, aim assist and the zoom pulse off: still.

Fix: a shaking link is one of the chain's known classes. The walking rule takes the chain off as before, and a seated
chain with a shake comes off whole in the scope, so client k's UI stays at its seat while slot 1's shots shake slot 1's
camera; X4's own player 1 keeps its shake. Counted `shake=`.

## 30 Nov: chains longer than any bound

Every effect adds its own link: in a fight the chain held more than the walk's first bound of 8 links (`other=` rising
with no class named, the UI still turning), and a big battle stacks more than any bound. So the walk goes up to
PWCAM_LINKS (64, a loop guard; X4's own seated chain has two links) and a longer chain whose links are all of known
classes comes off whole in the scope as well (walking or seated), counted `long=`.

## 30 Nov: the shakes' age

X4 ages a shake out of the chain at the camera's render (U::Camera slot 3, 0x983160): it asks every link's slot 54
whether it is over (the shake's 0x977bf0: its curve at the frame's time; the head's and the UI anchor's 0xb38c0:
never) and takes a finished one off (0x675f50 with free=1; the link's next goes into the camera's +0x20 or into the
link before it). That render runs in the scope, and with the chain off there client k's shakes never went: every
seated scope from slot 1's first hits to the end saw a shake and then more than 64 links.

Keeping the chain on for the render and skipping it only in the UI's camera rotation (U::Camera::UICameraBridge,
0x978750) still let the UI turn (the shakes sit in front of the head link, and the UI's rotation has another reader of
the chain). So the scope keeps the chain off, and at its exit, with X4's chain back, does what the render would have
done: every shaking link whose own slot 54 calls it finished goes, through X4's 0x675f50, the same unlink as the
render's, on the scope's thread in the same frame (the head and the anchor answer never, so only shakes are asked). A
fault in it ends the ageing (counted). Counted `aged=`.

Not yet (parity): the shake of client k's own shots and hits, which X4 makes for view point 1's camera only.

Status (PILOT_INPUTS present row): `walk_cam=on/scopes/other/lost[/other_vtable]` (lost: the chain was not ours at the
exit; X4's value stays), `seat_cam=on/scopes/whole/shake/long`, `cam_aged=aged/faults`.
