#ifndef BEEB_GUARD_H_
#define BEEB_GUARD_H_

#include <stdbool.h>
#include <stdint.h>

// Beeb Miner: keeps a single-chip 5 V Gamma (601/602) from ever hurting itself.
// No ESP-IDF in here, so beeb-release/guard_test.c can run it on a computer.

// Nothing may go above these, whatever a web page, the app or saved settings ask for.
#define BEEB_MAX_CORE_MV 1250
#define BEEB_MIN_CORE_MV 1000
#define BEEB_MAX_MHZ     1000.0f // 2.0 TH/s: about all a 5 V 6 A supply can feed

typedef enum { BEEB_GUARD_OK, BEEB_GUARD_SLOWER, BEEB_GUARD_FASTER, BEEB_GUARD_STOP } BeebGuardAction;

typedef struct {
    bool running;      // the chip is powered and mining
    float input_mv;    // supply voltage at the board
    float output_ma;   // current into the chip
    float power_w;
    float vr_c;        // voltage regulator
    float chip_c;      // -1 when unknown
    int fan_rpm;
} BeebGuardReadings;

typedef struct {
    float cap_mhz;     // highest clock allowed right now
    uint32_t since_running, since_step, since_calm;
    bool was_running;
    uint32_t bad_since[8];
    bool bad[8];
    const char * reason; // why the last action was taken
} BeebGuard;

void beeb_guard_init(BeebGuard * g);
/** Call about ten times a second. Changes cap_mhz itself on SLOWER and FASTER. STOP: cut the power and stay off. */
BeebGuardAction beeb_guard_check(BeebGuard * g, const BeebGuardReadings * r, float wanted_mhz, uint32_t now_ms);

#endif
