# Join precise: history

Why the join save is written and read at full precision. The module: `src/native/engine/session/join/join_precise.h`.
Oldest first.

## Rounded numbers everywhere (4 Nov 2026)

X4's save keeps every double to six significant digits (three decimals from 1000 up). Its attribute writer
`0x138380` and the script values go through one conversion, `0x13eb20` (out std::string, value, precision; precision
100 or more: six significant digits, or the integer digits and three; precision p below 100: p + 1 significant digits
below 1, the integer digits and p above). The load reads them back through the XML reader `0x12fd30`'s decimal parser
`0x14c3090`, which accumulates digits with scale *= 0.1 and is not correctly rounded. So a joiner started from rounded
times everywhere: last shot times, attack times, the AI scripts' `$waittime` (45,175 values of type time in one join
save), the bullets' times. Sections such as SHOOT and ATTK corrected them one kind at a time.

## Full precision for the join save only

The join save is written for the joiner only. While the saver's join save runs on its thread, the 34 calls of the
conversion go through one thunk slot (112) and it writes 17 significant digits, which name every double uniquely.
Each call is taken by swapping its rel32 with a compare-and-swap; the two whose rel32 crosses a 64-byte line are
written with a plain store, which is safe there because the save runs inside the gate's boundary with no engine frame
running. From the load to the admission the joiner's 89 calls of the parser go through slot 1008 (by CAS; the two
crossing ones stay native). A string of 16 or more significant digits is read exactly: strtod's candidate and its
neighbours, the one whose 17 digits are the string's. Every shorter string, as the game's own data writes them, goes
to the native parser. Both bodies are fingerprinted and every site's call is checked to reach its entry.

## Floats too (5 Nov 2026)

The float attribute writer `0x135fa0` and the other float callers convert through `0x137db0` (the same contract on the
float widened), which the double sites do not reach. The join save wrote every shoot controller's aim cone (`+0x80`,
`angle=`) as 0.0872665, and the joiner read `0x3db2b8c7` back for the session's `0x3db2b8c2`: five units in the last
place. A fixture actor's weapon checked its line of fire and fired on the joiner only. The 35 float sites go through
the same thunk slot; the hook tells them by their return address and writes the float's double in 17 significant
digits, which the parse side reads back to the same float.
