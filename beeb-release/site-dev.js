'use strict';
// The miner's web pages on this computer with a pretend miner behind them: node beeb-release/site-dev.js [port]
// GET /_log lists what the pages sent; POST /_set {..} changes what the pretend miner reports.
const http = require('node:http'), fs = require('node:fs'), path = require('node:path');
const web = path.join(__dirname, '../main/http_server'), log = [];
const page = (f) => fs.readFileSync(path.join(web, f), 'utf8').replace(/\{\{img:(\w+)\}\}/g, (_, n) => 'data:image/png;base64,' + fs.readFileSync(path.join(web, 'site', n + '.png'), 'base64'));
let up = Date.now() - 187000e3, down = 0;
const I = { power: 28.4, voltage: 5210, current: 19700, temp: 52.1, vrTemp: 71, fanspeed: 100, fanrpm: 8194, hashRate: 1836, hashRate_1m: 1841, hashRate_10m: 1838, hashRate_1h: 1836, errorPercentage: 0.4, sharesAccepted: 5312, sharesRejected: 3, bestDiff: 100105859, blockFound: 0, showNewBlock: false, blockHeight: 981144, networkDifficulty: 134676186573113, miningPaused: false, overheat_mode: 0, wifiRSSI: -56, responseTime: 42.3, version: 'dev', boardVersion: '602', nominalVoltage: 5, ASICModel: 'BM1370', resetReason: 'Power on', macAddr: '02:00:00:00:00:01', hostname: 'beebminer', fullHostname: 'beebminer.local', ipv4: '192.168.1.50', ssid: 'HomeNet', isUsingFallbackStratum: 0, stratumURL: 'pool.shbeebpool.com', stratumPort: 4331, stratumUser: 'bc1qexampleexampleexampleexampleexample.beeb0001', stratumTLS: 1, fallbackStratumURL: 'pool.shbeebpool.com', fallbackStratumPort: 4333, fallbackStratumUser: 'x', rotation: 0, displayTimeout: -1, autofanspeed: 0, manualFanSpeed: 100, frequency: 900, coreVoltage: 1200 };
const stats = () => ({ currentTimestamp: 43200000, labels: ['hashrate_1m', 'asicTemp', 'timestamp'], statistics: Array.from({ length: 720 }, (_, n) => [1840 + 40 * Math.sin(n / 9) + 25 * Math.sin(n * 1.7), 51 + 2 * Math.sin(n / 80), n * 60000]) });
http.createServer((q, r) => {
  let b = []; q.on('data', (d) => b.push(d)).on('end', () => {
    b = Buffer.concat(b); const u = q.url.split('?')[0], json = (o) => { r.setHeader('content-type', 'application/json'); r.end(JSON.stringify(o)); };
    if (u === '/_log') return json(log); if (u === '/_set') { Object.assign(I, JSON.parse(b)); return json(I); }
    if (Date.now() < down) return q.socket.destroy();
    if (q.method !== 'GET') log.push(`${q.method} ${u} ${u.endsWith('OTA') ? b.length + ' bytes' : b}`);
    if (u === '/' || u === '/home') { r.setHeader('content-type', 'text/html'); return r.end(page('site/index.html')); }
    if (u === '/beebsetup') { r.setHeader('content-type', 'text/html'); return r.end(page('beebsetup.html')); }
    if (u === '/beebsetup/info') return json({ code: '0001', apSSID: 'Bitaxe_0001', apMode: !!process.env.AP });
    if (u === '/api/system/info') return json({ ...I, uptimeSeconds: Math.floor((Date.now() - up) / 1000) });
    if (u === '/api/system/statistics') return json(stats());
    if (u === '/api/system/wifi/scan') return json({ networks: [{ ssid: 'HomeNet', rssi: -50, authmode: 3 }, { ssid: '<b>Neighbour</b>', rssi: -80, authmode: 3 }, { ssid: 'HomeNet', rssi: -70, authmode: 3 }] });
    if (u === '/api/system' && q.method === 'PATCH') { Object.assign(I, JSON.parse(b)); return r.end(); }
    if (u === '/api/system/pause' || u === '/api/system/resume') { I.miningPaused = u.endsWith('pause'); I.hashRate = I.hashRate_1m = I.miningPaused ? 0 : 1840; return json({}); }
    if (u === '/api/system/blockFound/dismiss') { I.showNewBlock = false; return json({}); }
    if (u === '/api/system/restart' || u.endsWith('OTA')) { r.end('ok'); down = Date.now() + 6000; up = down; return; }
    if (u === '/api/system/identify') return json({});
    r.statusCode = 404; r.end('not found');
  });
}).listen(+process.argv[2] || 8098, '127.0.0.1', () => console.log('ready'));
