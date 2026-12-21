#ifndef BEEB_BLE_H_
#define BEEB_BLE_H_

#include <stdbool.h>
#include "global_state.h"

/** The 10 characters after the # in the setup QR code, new every time the miner starts. */
const char * beeb_ble_secret(void);
/** Bluetooth setup, on only while the miner has no WiFi. */
void beeb_ble_start(GlobalState * state);
/** True from the moment new settings work until the restart, so mining doesn't start for a second in between. */
bool beeb_ble_restarting(void);

#endif
