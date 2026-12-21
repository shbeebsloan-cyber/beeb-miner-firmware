#include "beeb_guard.h"
#include <math.h>
#include <string.h>

#define STEP_MHZ 25.0f
#define MIN_MHZ  400.0f

void beeb_guard_init(BeebGuard * g)
{
    memset(g, 0, sizeof(*g));
    g->cap_mhz = BEEB_MAX_MHZ;
}

// True once a condition has held without a break for hold_ms: one odd reading never trips anything.
static bool held(BeebGuard * g, int i, bool bad, uint32_t hold_ms, uint32_t now)
{
    if (!bad) { g->bad[i] = false; return false; }
    if (!g->bad[i]) { g->bad[i] = true; g->bad_since[i] = now; }
    return now - g->bad_since[i] >= hold_ms;
}

BeebGuardAction beeb_guard_check(BeebGuard * g, const BeebGuardReadings * r, float wanted_mhz, uint32_t now)
{
    if (!r->running) {
        g->was_running = false;
        memset(g->bad, 0, sizeof(g->bad));
        return BEEB_GUARD_OK;
    }
    if (!g->was_running) { g->was_running = true; g->since_running = g->since_step = g->since_calm = now; }

    // Written as !(good) so that a reading that is not a number counts as bad.
    bool settled = now - g->since_running > 20000; // the fan and the chip's own thermometer need a moment
    const char * stop = NULL;
    if (held(g, 0, !(r->output_ma < 28000), 300, now)) stop = "Chip current too high";
    if (held(g, 1, !(r->power_w < 40), 1000, now)) stop = "Power too high";
    if (held(g, 2, !(r->vr_c < 95), 1000, now)) stop = "Voltage regulator too hot";
    if (held(g, 3, !(r->input_mv > 4600 && r->input_mv < 5800), 1000, now)) stop = "Power supply is not a steady 5 V";
    if (held(g, 4, settled && r->fan_rpm < 500, 10000, now)) stop = "Fan is not spinning";
    if (held(g, 5, settled && !(r->chip_c > 0 && r->chip_c < 110), 10000, now)) stop = "Chip temperature unknown";
    if (stop) { g->reason = stop; return BEEB_GUARD_STOP; }

    const char * slow = NULL;
    if (r->vr_c > 85) slow = "voltage regulator warm";
    else if (r->chip_c > 69) slow = "chip warm";
    else if (r->input_mv < 4900) slow = "supply voltage sagging";
    else if (r->output_ma > 24500) slow = "chip current near its limit";
    if (held(g, 6, slow != NULL, 3000, now) && now - g->since_step >= 5000) {
        float from = fminf(g->cap_mhz, wanted_mhz);
        g->since_step = g->since_calm = now;
        if (from <= MIN_MHZ) return BEEB_GUARD_OK; // already as slow as it goes; the limits above still stop it
        g->cap_mhz = fmaxf(from - STEP_MHZ, MIN_MHZ);
        g->reason = slow;
        return BEEB_GUARD_SLOWER;
    }

    bool calm = r->vr_c < 78 && r->chip_c < 63 && r->input_mv > 5000 && r->output_ma < 23500;
    if (!calm) g->since_calm = now;
    if (g->cap_mhz < BEEB_MAX_MHZ && g->cap_mhz < wanted_mhz && now - g->since_calm >= 600000) {
        g->since_calm = now;
        g->cap_mhz = fminf(g->cap_mhz + STEP_MHZ, BEEB_MAX_MHZ);
        g->reason = "cool again";
        return BEEB_GUARD_FASTER;
    }
    return BEEB_GUARD_OK;
}
