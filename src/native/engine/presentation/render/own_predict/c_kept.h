/* Own predict, kept C parts while the module is in Rust (the state, the models, the records, the rate paths,
 * the smoothing, a slot's reset and checks, the step, arming and the frame are Rust): the engine reads,
 * presenting and the rows, in the C's include order.
 * Included by the generated rust.h only. */
#include "presentation/render/own_predict/reads.h"
#include "presentation/render/own_predict/present.h"
#include "presentation/render/own_predict/rows.h"
