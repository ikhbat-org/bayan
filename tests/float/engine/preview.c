/* The new float engine under the old entry points' names, for tests/float/run.sh with ENGINE=preview (docs/float.md
 * F2): the F1 driver's emitted C is compiled with -Dbyn_w_f64=byn_preview_w_f64 (and f32, parse), so its `string(x)`
 * and `tryParse` run the engine while the runtime it links stays as it is. F3 removes this file with the swap. */
#include "bayan-rt.h"
#include <string.h>

void byn_preview_w_f64(byn_writer* w, double v) {
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    byn_fp_w_short(w, b, false);
}

void byn_preview_w_f32(byn_writer* w, float v) {
    uint32_t b;
    memcpy(&b, &v, sizeof b);
    byn_fp_w_short(w, b, true);
}

bool byn_preview_float_parse(byn_str s, bool single, double* out) { return byn_fp_parse(s, single, out); }
