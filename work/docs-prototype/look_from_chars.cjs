const {chromium, devices} = require('playwright');
const http = require('http'), fs = require('fs');
const root = __dirname + '/out/site/', shots = __dirname + '/out/shots/';
const types = {html: 'text/html', js: 'text/javascript', css: 'text/css', wasm: 'application/wasm'};
const server = http.createServer((q, r) => {
  const f = root + q.url.slice(1);
  if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); }
  r.writeHead(200, {'content-type': types[f.split('.').pop()]});
  r.end(fs.readFileSync(f));
}).listen(8098);
(async () => {
  const b = await chromium.launch(), at = 'http://127.0.0.1:8098/';
  const {defaultBrowserType, ...phone} = devices['iPhone 13'];
  let p = await (await b.newContext({...phone, javaScriptEnabled: false})).newPage();
  await p.goto(at + 'from_chars.html');
  await p.screenshot({path: shots + 'from_chars-nojs.png', fullPage: true});
  await p.goto(at + 'from_chars.3.html');
  await p.screenshot({path: shots + 'from_chars-man.png', fullPage: true});
  p = await (await b.newContext(phone)).newPage();
  p.setDefaultTimeout(9000);
  p.on('pageerror', e => console.log('page error:', e.stack));
  await p.goto(at + 'from_chars.html');
  await p.click('.run');
  await p.waitForSelector('.status.ok, .status.wrong');
  console.log('run:', await p.textContent('.status'));
  const put = (from, to) => p.evaluate(([from, to]) => {
    const a = document.querySelector('textarea'), i = a.value.indexOf(from);
    a.focus();
    a.value = a.value.replace(from, to);
    a.setSelectionRange(i + to.length, i + to.length);
    a.dispatchEvent(new Event('input'));
  }, [from, to]);
  const change = async (from, to) => {
    if (await p.isVisible('text=Reset')) await p.click('text=Reset');
    await put(from, to);
    await p.waitForTimeout(300);
    console.log(JSON.stringify(to), '|', await p.textContent('.status'), '|', await p.textContent('.printed'), '|', await p.$$eval('.words li', l => l.map(x => x.textContent).join(' ')));
  };
  await change('05:12:07', '06:12:07');
  await change('night.contains(time.local)', 'time.local');
  await change('night.contains(time.local)', 'night.');
  await change('night.contains(time.local)', 'night');
  await change('night.contains(time.local)', 'cbor::from_chars("no time", time)');
  await change('night.contains(time.local)', 'night.contains(line)');
  await change('T06:00', 'T04:00');
  const wide = await (await b.newContext({viewport: {width: 1280, height: 900}})).newPage();
  await wide.goto(at + 'from_chars.html');
  await wide.waitForTimeout(500);
  await wide.screenshot({path: shots + 'from_chars-wide.png', fullPage: true});
  await b.close();
  server.close();
})();
