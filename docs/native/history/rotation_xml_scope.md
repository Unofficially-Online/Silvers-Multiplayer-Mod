# Rotation XML scope: history

What was found, and why the code is the way it is. Module: `src/native/engine/determinism/float/rotation_xml_scope.h`
(before the move `rotation_xml_scope.h`, same name). Newest last.

## 2026-10-28: the version-2 selection, shared by both platforms

An Agent's saved pose is `<movement class="navigation|player"><position><read|write><offset>` with an optional
`<rotation pitch= yaw= roll=>` child of the offset (and a `<position>` sibling). X4 loads it twice, once per pathing
state bank: role 0 is `<read>` (the bank the read selector names), role 1 is `<write>`. The XML tag table of 9.00 gives
the name ids movement `0x2b2`, position `0x340`, read `0x382`, write `0x52f`, offset `0x2dc`, rotation `0x3e7`; the
class attribute's id is `0xbb`. In a parsed node the name id is the 32-bit word at `+12`; children and attributes are
small vectors whose fields the platform layout (rotation_xml_input.h) names.

The selection is passive: bounded copies only. The callers still own excluding X4's Load, calling X4's original
reader once, and publishing the output.

A unique selected child is required at each level; unrelated siblings are allowed on purpose (a movement record also
holds target point data). The class attribute must be exactly `navigation` or `player`, and the offset must have no
attributes and only position and rotation children (a quaternion child is refused: not this capability).

Every read of the selection and of the numbers goes into one bounded replay log, so the import can check after X4's
own reader ran that the same bytes are still at the same addresses. On any refusal the caller's output is untouched.

The source is what each platform's hook can see: on Windows the hook sits on the rotation child (the tail transfer to
the rotation reader), on Linux on the offset reader, which also sees records without a rotation. `x4rs_capture` takes
the hooked node and checks it is the node the walk found.
