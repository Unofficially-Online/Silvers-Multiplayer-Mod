/* X4 library: every fact about X4.exe the gate uses, by X4 class, behind named functions.
 * Modules read X4 objects through value handles and getters, call X4's functions through wrappers, and name
 * the X4 functions they depend on; they never hold a pointer into X4 or write an X4 address.
 * The facts are data (src/native/engine/x4/data, generated into generated/); x4/builds.h maps 9.00 RVAs to
 * the running build. Included by the gate unit right after x4/builds.h, before every module.
 * Rules: docs/NATIVE-SOURCE-LAYOUT.md section 5. */
#pragma once

#include "x4/core.h"
#include "x4/generated/facts.h"
#include "x4/code.h"
#include "x4/component.h"
#include "x4/universe.h"
#include "x4/player.h"
#include "x4/registry.h"
#include "x4/camera.h"
#include "x4/patch.h"
#include "x4/function.h"
