# Mining near: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/attention/mining_near.h`
(before the move `lockstep_mining_near.h`). Newest last.

## 2026-11-05: one distance core for both gates

AI mining asks X4's region object search (Windows `0x7884a0`, Linux `0x1f47b20`, called from
Scripts::FindRegionObjectWithYieldInSectorAction and `0x7880c0`) for an object to mine. The search returns nothing
when a camera is within 50 km of the requested position: X4 compares the squared distance, in single precision,
against 2.5e9. So each client's own camera picked the AI miners' asteroids, and the clients' worlds parted.

The region camera's mining group asks the same question of the latched view points instead (the players' ships):
- `f` is the frame's transform and `v` the view point's, both from GetTransformRelativeTo into the cluster at the same
  game time: a translation, then three rows (16 floats);
- `pos` is the requested position in the frame;
- the distance is the view point's offset from the frame, expressed in the frame's rows, minus `pos`, squared.

The best (smallest) squared distance over the candidates decides; "no candidate" is passed as a negative value and is
never near. The boundary itself is not near: 50,000 squared is exactly 2.5e9 in float, and the test checks the value
on the boundary and one ulp inside and outside it.

The core lives in its own file so that the Windows gate (`lockstep_region_camera.h`, `rc_mining_near`) and the Linux
gate (`linux/gate_mining_camera.h`) share one copy: the association of a miner with a view point cannot drift between
the platforms. The shared test (`test_lockstep_mining_near.h`) is included by both gates' test programs.
