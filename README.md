# Beeb Miner firmware

Firmware for the Beeb Miner, a small Bitcoin miner made for people who have never mined before. It runs on Bitaxe hardware (ESP32-S3 with a BM1370 or BM1368 chip) and is developed for the **Bitaxe 602**.

It is a modified version of [ESP-Miner](https://github.com/bitaxeorg/ESP-Miner) by the Bitaxe open-source community. Most of the code here is theirs, and their history is kept in this repository. This project is not made or endorsed by them.

## What is different from ESP-Miner

Changed in December 2026, starting from ESP-Miner commit `9f18b7d`:

- **Its own website on the miner** in place of AxeOS, in plain words: Home, Stats, Settings and Help (`main/http_server/site`).
- **Setup over Bluetooth** from the Shbeeb Pool app. Settings are sent encrypted, with a secret shown only on the miner's screen (`main/beeb_ble.c`, `main/beeb_crypto.c`).
- **Setup in a browser** at `/beebsetup`, which checks the payout address for typing mistakes.
- **A safety guard for the 602** that slows down or stops the miner on heat, current, supply voltage or fan problems (`main/power/beeb_guard.c`).
- **Limits** of 1000 MHz and 1250 mV.
- **Coin and pool symbols** on the small screen.
- Default pool: Shbeeb Pool. Any other pool can be set.

## Before you use it

- **Use the right power supply.** A 602 needs 5 V. 12 V destroys it.
- The safety guard has been tested with simulated faults, not with real ones. Running a miner is at your own risk, and there is no warranty.
- Changing speed settings can damage hardware.
- The setup page offers coins that are not all live on Shbeeb Pool yet.
- There are no ready-made downloads here yet.
- Anyone on the same network can open the miner's website and change its settings. Keep it on a network you trust.

## Build

You need [ESP-IDF v5.5.3](https://docs.espressif.com/projects/esp-idf/en/v5.5.3/esp32s3/get-started/).

```bash
git clone --recursive https://github.com/shbeebsloan-cyber/beeb-miner-firmware.git
cd beeb-miner-firmware
. ~/esp-idf-v5.5.3/export.sh
idf.py set-target esp32s3
idf.py build
```

The result is `build/esp-miner.bin`. A miner that already runs this firmware can install it under Settings, "Update the software". `beeb-release/package.sh` makes the files for a blank board.

## Try the website without a miner

```bash
node beeb-release/site-dev.js
```

Then open http://localhost:8098. The miner behind it is pretend.

## Tests

```bash
cc -I main/power beeb-release/guard_test.c main/power/beeb_guard.c -lm -o guard_test && ./guard_test
```

## Licence

GNU General Public License version 3, the same as ESP-Miner. See [LICENSE](LICENSE). The original README is in [doc/ESP-MINER-README.md](doc/ESP-MINER-README.md).

The Beeb Miner and Shbeeb Pool names and logos are not covered by that licence. Coin logos belong to their projects.
