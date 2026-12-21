#!/usr/bin/env python3
"""Production flashing for Beeb Miners: plug in a board, it gets flashed,
checked and logged, unplug, plug in the next.

    . ~/esp-idf-v5.5.3/export.sh
    python beeb-release/flash-batch.py --board 601

For each board it:
  1. writes every image from the release manifest (factory settings included),
     at the offsets the manifest gives, and checks each one's hash,
  2. restarts it and watches its log: the firmware version must match the
     release, and with the factory settings the board runs the Bitaxe
     self-test (ASIC, power, fan, hashrate) on first boot, which must pass,
  3. prints PASS or FAIL in big letters, with the 4-character code the
     miner shows on its screen (write it on the box), and adds a line to
     units.csv.

--expect boot only checks that the firmware starts (for boards without a
mining chip, or a quick re-flash); --once does one board and stops.
"""
import argparse, csv, datetime, glob, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))


def ports():
    return set(glob.glob('/dev/cu.usbmodem*') + glob.glob('/dev/ttyACM*'))


def wait_for_new_port(before):
    print('\nPlug in the next board... (Ctrl-C to stop)', flush=True)
    while True:
        now = ports()
        new = sorted(now - before)
        if new:
            time.sleep(1.5)  # let the USB device settle
            return new[0]
        before &= now  # forget ports that were unplugged
        time.sleep(0.5)


def wait_for_unplug(port):
    print(f'Unplug the board ({port}).', flush=True)
    while os.path.exists(port):
        time.sleep(0.5)


def flash(port, manifest, out_dir, nvs_override):
    args = [sys.executable, '-m', 'esptool', '--chip', 'esp32s3', '-p', port, '-b', '921600',
            '--before', 'default_reset', '--after', 'no_reset',
            'write_flash', '--flash_mode', 'dio', '--flash_size', '16MB', '--flash_freq', '80m']
    for part in manifest['parts']:
        path = os.path.join(out_dir, part['path'])
        if part.get('settings') and nvs_override:
            path = nvs_override
        args += [part['offset'], path]
    r = subprocess.run(args, capture_output=True, text=True)
    out = r.stdout + r.stderr
    mac = (re.search(r'MAC: ([0-9a-f:]{17})', out) or [None, ''])[1]
    verified = out.count('Hash of data verified')
    ok = r.returncode == 0 and verified == len(manifest['parts'])
    err = '' if ok else (re.findall(r'(?im)^.*(?:error|fatal).*$', out) or [out.strip()[-200:]])[-1]
    return ok, mac, verified, err


def screen_code(sta_mac):
    """The setup WiFi is Bitaxe_XXXX from the softAP MAC, which is the station MAC + 1."""
    if not sta_mac:
        return '????'
    n = int(sta_mac.replace(':', ''), 16) + 1
    return f'{(n >> 8) & 0xff:02X}{n & 0xff:02X}'


def watch(port, version, expect, timeout):
    import serial
    s = serial.Serial(port, 115200, timeout=0.2)
    s.dtr = False
    s.rts = True
    time.sleep(0.1)
    s.rts = False  # hard reset into the new firmware
    buf, booted, result, detail = '', False, None, ''
    end = time.time() + timeout
    try:
        while time.time() < end:
            try:
                chunk = s.read(4096)
            except serial.SerialException:
                # the board re-enumerates when it restarts after the self-test
                s.close()
                time.sleep(1)
                if not os.path.exists(port):
                    continue
                s = serial.Serial(port, 115200, timeout=0.2)
                continue
            if not chunk:
                continue
            buf += re.sub(r'\x1b\[[0-9;]*m', '', chunk.decode('utf-8', 'replace'))
            if not booted and f'Firmware Version: {version}' in buf:
                booted = True
                if expect == 'boot':
                    return True, 'firmware started'
            if 'SELF-TEST PASS' in buf:
                return booted, 'self-test passed'
            m = re.search(r'([A-Za-z0-9 ]*test failed[^\r\n]*|SELF-TEST FAIL[^\r\n]*|Aborting self-test[^\r\n]*|[A-Z]+:FAIL)', buf)
            if m:
                return False, m.group(1).strip()
            if re.search(r'Guru Meditation|abort\(\) was called|Rebooting\.\.\.', buf) and not booted:
                return False, 'firmware crashed while starting'
    finally:
        try:
            s.close()
        except Exception:
            pass
    if not booted:
        return False, f'no "{version}" start-up line within {timeout} s'
    return False, f'no self-test result within {timeout} s'


def banner(ok, line):
    word = 'PASS' if ok else 'FAIL'
    bar = '#' * 44
    print(f'\n{bar}\n#{word:^42}#\n#{line[:42]:^42}#\n{bar}\a', flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--board', default='601', help='601, 602 or 801 (picks manifest-<board>.json)')
    ap.add_argument('--release', default=os.path.join(HERE, 'out'), help='folder made by package.sh')
    ap.add_argument('--log', default=os.path.join(HERE, 'units.csv'))
    ap.add_argument('--expect', choices=['selftest', 'boot'], default='selftest')
    ap.add_argument('--nvs', help='settings image to write instead of the factory one (testing only)')
    ap.add_argument('--timeout', type=int, default=240, help='seconds to wait for the result')
    ap.add_argument('--port', help='flash this port now instead of waiting for a new one')
    ap.add_argument('--once', action='store_true')
    a = ap.parse_args()

    with open(os.path.join(a.release, f'manifest-{a.board}.json')) as f:
        manifest = json.load(f)
    version = manifest['version']
    print(f'Beeb Miner production flashing: {manifest["board"]}, firmware {version}')
    new_log = not os.path.exists(a.log)
    count = passed = 0
    seen = ports()
    while True:
        port = a.port or wait_for_new_port(seen)
        a.port = None
        started = time.time()
        print(f'Flashing {port}...', flush=True)
        ok, mac, verified, err = flash(port, manifest, a.release, a.nvs)
        code = screen_code(mac)
        if not ok:
            result_ok, detail = False, f'flash failed ({verified}/{len(manifest["parts"])} parts verified): {err}'
        else:
            print(f'Flashed and verified. Board {mac}, screen code {code}. Checking it...', flush=True)
            result_ok, detail = watch(port, version, a.expect, a.timeout)
        count += 1
        passed += result_ok
        banner(result_ok, f'code {code}' if result_ok else detail)
        if not result_ok:
            print(f'Reason: {detail}')
        with open(a.log, 'a', newline='') as f:
            w = csv.writer(f)
            if new_log:
                w.writerow(['time', 'board', 'firmware', 'mac', 'screen_code', 'result', 'detail', 'seconds'])
                new_log = False
            w.writerow([datetime.datetime.now().isoformat(timespec='seconds'), a.board, version, mac, code,
                        'PASS' if result_ok else 'FAIL', detail, round(time.time() - started)])
        print(f'{passed} of {count} passed so far. Logged to {a.log}')
        if a.once:
            break
        wait_for_unplug(port)
        seen = ports()
    sys.exit(0 if passed == count else 1)


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        print('\nStopped.')
