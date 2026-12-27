// The order of the requests, and how long the page stands still after the first change, with a processor four times slower.
const {chromium} = require('playwright'); const http = require('http'), fs = require('fs'), zlib = require('zlib');
const types = {html: 'text/html', js: 'text/javascript', css: 'text/css', wasm: 'application/wasm'};
const s = http.createServer((q, r) => { const f = __dirname + '/out/site' + q.url; if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); }
r.writeHead(200, {'content-type': types[q.url.split('.').pop()] ?? 'text/plain', 'content-encoding': 'gzip'}); r.end(zlib.gzipSync(fs.readFileSync(f), {level: 9})); }).listen(8098);
(async () => { const b = await chromium.launch(), p = await b.newPage(); const c = await p.context().newCDPSession(p);
await c.send('Emulation.setCPUThrottlingRate', {rate: 4});
await c.send('Network.enable'); await c.send('Network.emulateNetworkConditions', {offline: false, latency: 85, downloadThroughput: 1125000, uploadThroughput: 400000});
await p.goto('http://127.0.0.1:8098/decode.html'); await p.click('.run'); await p.waitForSelector('.status.ok');
console.log(await p.evaluate(() => [...performance.getEntriesByType('paint').map(e => e.name + ' ' + Math.round(e.startTime)), 'load ' + Math.round(performance.getEntriesByType('navigation')[0].loadEventEnd), ...performance.getEntriesByType('resource').map(e => e.name.split('/').pop() + ' ' + Math.round(e.startTime) + '..' + Math.round(e.responseEnd) + ' ms, ' + e.encodedBodySize + ' bytes')].join('\n')));
await p.evaluate(() => { window.longest = 0; let t = performance.now(); (function f() { const n = performance.now(); longest = Math.max(longest, n - t); t = n; requestAnimationFrame(f); })(); });
await p.locator('textarea').focus(); await p.keyboard.type('x'); const t = Date.now();
await p.waitForTimeout(6000); console.log('longest time without a picture:', Math.round(await p.evaluate(() => longest)), 'ms');
await b.close(); s.close(); })().catch(e => { console.log(e); process.exit(1); });
