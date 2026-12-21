// cc -I main/power beeb-release/guard_test.c main/power/beeb_guard.c -lm -o /tmp/guard_test && /tmp/guard_test
#include "beeb_guard.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static const BeebGuardReadings GOOD = {true, 5210, 19650, 28.5, 72, 51.5, 8194}; // the real 602 at 900 MHz, 1.2 V
static uint32_t t;
// Runs for ms and returns the first action that is not OK, with the time it took.
static BeebGuardAction run(BeebGuard * g, BeebGuardReadings r, uint32_t ms, uint32_t * took)
{
    for (uint32_t i = 0; i < ms; i += 100, t += 100) {
        BeebGuardAction a = beeb_guard_check(g, &r, 900, t);
        if (a != BEEB_GUARD_OK) { if (took) *took = i; t += 100; return a; }
    }
    return BEEB_GUARD_OK;
}
static void stops(BeebGuardReadings r, uint32_t within, const char * why)
{
    BeebGuard g; beeb_guard_init(&g); uint32_t took = 0;
    CHECK(run(&g, GOOD, 60000, NULL) == BEEB_GUARD_OK);
    BeebGuardAction a;
    while ((a = run(&g, r, 60000, &took)) == BEEB_GUARD_SLOWER) {}
    CHECK(a == BEEB_GUARD_STOP); CHECK(took <= within); CHECK(!strcmp(g.reason, why));
    printf("ok  %-36s stops in %u ms\n", why, took);
}

int main(void)
{
    BeebGuard g; BeebGuardReadings r;
    for (int k = 0; k < 2; k++) { // the second time across the clock's 49-day wrap
        t = k ? 0xFFFFFFFFu - 30000 : 0;
        beeb_guard_init(&g);
        CHECK(run(&g, GOOD, 24 * 3600 * 1000, NULL) == BEEB_GUARD_OK); CHECK(g.cap_mhz == BEEB_MAX_MHZ);
    }
    printf("ok  a normal day at 900 MHz changes nothing\n");

    r = GOOD; r.output_ma = 29000; stops(r, 300, "Chip current too high");
    r = GOOD; r.power_w = 41; stops(r, 1000, "Power too high");
    r = GOOD; r.vr_c = 96; stops(r, 1000, "Voltage regulator too hot");
    r = GOOD; r.vr_c = NAN; stops(r, 1000, "Voltage regulator too hot");
    r = GOOD; r.input_mv = 12000; stops(r, 1000, "Power supply is not a steady 5 V");
    r = GOOD; r.input_mv = 4500; stops(r, 1000, "Power supply is not a steady 5 V");
    r = GOOD; r.fan_rpm = 0; stops(r, 10000, "Fan is not spinning");
    r = GOOD; r.chip_c = -1; stops(r, 10000, "Chip temperature unknown");
    r = GOOD; r.chip_c = 127; stops(r, 10000, "Chip temperature unknown");

    beeb_guard_init(&g); r = GOOD; r.output_ma = 60000; // a single wild reading
    CHECK(run(&g, GOOD, 30000, NULL) == BEEB_GUARD_OK);
    CHECK(beeb_guard_check(&g, &r, 900, t) == BEEB_GUARD_OK); t += 100;
    CHECK(run(&g, GOOD, 30000, NULL) == BEEB_GUARD_OK);
    printf("ok  one wild reading is ignored\n");

    BeebGuardReadings slow[4] = {GOOD, GOOD, GOOD, GOOD};
    slow[0].vr_c = 88; slow[1].chip_c = 71; slow[2].input_mv = 4850; slow[3].output_ma = 25000;
    for (int i = 0; i < 4; i++) {
        beeb_guard_init(&g);
        CHECK(run(&g, GOOD, 30000, NULL) == BEEB_GUARD_OK);
        CHECK(run(&g, slow[i], 60000, NULL) == BEEB_GUARD_SLOWER); CHECK(g.cap_mhz == 875);
        CHECK(run(&g, slow[i], 60000, NULL) == BEEB_GUARD_SLOWER); CHECK(g.cap_mhz == 850);
        uint32_t took = 0;
        CHECK(run(&g, GOOD, 3600000, &took) == BEEB_GUARD_FASTER); CHECK(took >= 599000); CHECK(g.cap_mhz == 875);
        CHECK(run(&g, GOOD, 3600000, NULL) == BEEB_GUARD_FASTER); CHECK(g.cap_mhz == 900);
        CHECK(run(&g, GOOD, 3600000, NULL) == BEEB_GUARD_OK);
        for (int n = 0; n < 100; n++) run(&g, slow[i], 6000, NULL);
        CHECK(g.cap_mhz == 400);
    }
    printf("ok  too warm, sagging or near the current limit: slows down in steps, then recovers\n");

    beeb_guard_init(&g); r = GOOD; r.running = false; r.fan_rpm = 0; r.chip_c = -1; r.output_ma = 0;
    CHECK(run(&g, r, 600000, NULL) == BEEB_GUARD_OK);
    printf("ok  paused is left alone\nPASS\n");
    return 0;
}
