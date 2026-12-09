/* Own predict, kept C parts while the module is in Rust (the models are Rust): the records, the rates, the
 * rate model's paths, runs and scores, the smoothing, a slot's reset, the step, presenting, control and the
 * rows, in the C's include order.
 * Included by the generated rust.h only. */
#include "presentation/render/own_predict/records.h"
#include "presentation/render/own_predict/rate_paths.h"
#include "presentation/render/own_predict/smooth.h"
#include "presentation/render/own_predict/slot.h"
#include "presentation/render/own_predict/step.h"
#include "presentation/render/own_predict/present.h"
#include "presentation/render/own_predict/control.h"
#include "presentation/render/own_predict/rows.h"
