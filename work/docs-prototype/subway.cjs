// Loads a page over a simulated line: EDGE, and EDGE in the subway. It is real HTTP/2 with TLS, and a line of its own
// carries the bytes: one rate for all, a time for each way that changes, the slow start of TCP, lost packets that
// come again later and hold up what is behind them, and tunnels in which nothing moves.
// usage: node subway.cjs <directory of the site> <page> [edge|subway|throttled]
const {chromium, devices} = require('playwright');
const http2 = require('http2'), net = require('net'), fs = require('fs'), zlib = require('zlib'), cp = require('child_process'), os = require('os'), path = require('path');
const [dir, page, only] = process.argv.slice(2), types = {html: 'text/html', js: 'text/javascript', css: 'text/css', wasm: 'application/wasm'};
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'subway-'));
// The certificates of a public server are about 3 KB, so the one of this server has that size.
cp.execFileSync('openssl', ['req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-days', '2', '-subj', '/CN=localhost', '-addext', 'nsComment=' + 'x'.repeat(2500), '-keyout', tmp + '/k', '-out', tmp + '/c'], {stdio: 'pipe'});
const server = http2.createSecureServer({key: fs.readFileSync(tmp + '/k'), cert: fs.readFileSync(tmp + '/c')}, (q, r) => {
  const f = dir + q.url; if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); }
  r.writeHead(200, {'content-type': types[q.url.split('.').pop()] ?? 'text/plain', 'content-encoding': 'gzip'}); r.end(zlib.gzipSync(fs.readFileSync(f), {level: 9})); });
const packet = 1360, first_window = 10;
function line({rate, up = rate, way, jitter, loss, tunnel}, seed) {
  let n = seed; const random = () => (n = (n * 48271) % 2147483647) / 2147483647;
  const start = Date.now(); let free = [0, 0];
  // Nothing moves in a tunnel: what comes into it goes on behind it.
  const outside = t => { if (!tunnel) return t; const at = t - start - tunnel.from; return at >= 0 && at < tunnel.time ? start + tunnel.from + tunnel.time : t; };
  return net.createServer({allowHalfOpen: false}, a => {
    a.setNoDelay(); const b = net.connect(server.address().port, '127.0.0.1'); b.setNoDelay();
    const opened = Date.now() + 2 * way; // the first two packets of TCP
    [[a, b, 0], [b, a, 1]].forEach(([from, to, d]) => { let last = outside(opened), sent = 0; const queue = [];
      // The parts leave in the order in which they came.
      const forward = () => setTimeout(() => { to.destroyed || to.write(queue.shift()[1]); if (queue.length) forward(); }, Math.max(0, queue[0][0] - Date.now()));
      from.on('data', data => { for (let i = 0; i < data.length; i += packet) { const part = data.subarray(i, i + packet);
          const window = Math.floor(Math.log2(sent++ / first_window + 1)) * 2 * way; // each round doubles the packets
          let t = Math.max(Date.now(), opened + window, free[d]); t = outside(t); free[d] = t + part.length * 8000 / (d ? rate : up);
          let there = free[d] + way + random() * jitter; if (random() < loss) there += 2 * way + 200 + jitter;
          last = Math.max(last, outside(there)); queue.push([last, part]); if (queue.length === 1) forward(); } });
      from.on('close', () => setTimeout(() => to.destroy(), Math.max(0, last - Date.now()) + 5)); from.on('error', () => {}); }); });
}
const edge = {rate: 200000, way: 200, jitter: 0, loss: 0}, subway = {rate: 120000, way: 250, jitter: 200, loss: 0.03};
const cases = [['EDGE', edge], ...[1000, 2000, 4500].map(from => [`subway, tunnel of 4 s after ${from / 1000} s`, {...subway, tunnel: {from, time: 4000}}]),
  // A contract whose volume is used up: LTE, which a provider holds at the rate of ISDN or at a part of it.
  // 64 down and 16 up: Telekom; 32 and 32: contracts of o2 and congstar; 16 and 16: the least that ever was.
  ...[[64, 16], [32, 32], [16, 16]].map(([k, up]) => [`throttled to ${k} kbit/s down, ${up} up`, {rate: k * 1000, up: up * 1000, way: 40, jitter: 20, loss: 0}])].filter(([name]) => !only || name.toLowerCase().startsWith(only));
server.listen(0, '127.0.0.1', async () => { const b = await chromium.launch({args: ['--ignore-certificate-errors']}), {defaultBrowserType, ...phone} = devices['iPhone 13'];
  const once = async (conditions, seed) => { const l = line(conditions, seed); await new Promise(d => l.listen(0, '127.0.0.1', d));
    const c = await b.newContext({...phone, ignoreHTTPSErrors: true}), p = await c.newPage(); 
    await p.goto(`https://127.0.0.1:${l.address().port}/${page}`, {waitUntil: 'commit', timeout: 60000});
    await p.waitForFunction(() => performance.getEntriesByName('first-contentful-paint').length, null, {timeout: 60000});
    const text = await p.evaluate(() => performance.getEntriesByName('first-contentful-paint')[0].startTime);
    const there = await p.waitForFunction(() => performance.getEntriesByType('resource').find(e => e.name.endsWith('.wasm') && e.transferSize)?.responseEnd, null, {timeout: 60000});
    const runs = await there.jsonValue(); await c.close(); l.close(); return [text, runs]; };
  for (const [name, conditions] of cases) { const all = await Promise.all([11, 222, 3333].map(seed => once(conditions, seed))), mid = i => (all.map(x => x[i]).sort((x, y) => x - y)[1] / 1000).toFixed(1);
    console.log(path.basename(dir), '|', name, '| text after', mid(0), 's | interpreter there after', mid(1), 's'); }
  await b.close(); server.close(); fs.rmSync(tmp, {recursive: true}); process.exit(0); });
