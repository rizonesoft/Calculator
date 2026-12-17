/* The calculator engine: no window, no Windows call, no C library. Include this for all of it. */
#pragma once
#include <stdint.h>
#include "expr.h"
#include "dates.h"
#include "convert.h"
#include "display.h"
#include "func.h"
#include "history.h"
#include "layout.h"
#include "num.h"
#include "prog.h"
#include "standard.h"
#include "units.h"

/* Returns 0 when the engine is ready to use. */
int32_t engine_version(void);
