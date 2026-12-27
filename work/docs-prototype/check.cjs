// Drives the built pages in a phone browser: without JavaScript, then with it.
const {chromium, devices} = require('playwright');
const http = require('http'), fs = require('fs');
const root = __dirname + '/out/site/', shots = __dirname + '/out/shots/';
const types = {html: 'text/html', js: 'text/javascript', css: 'text/css', wasm: 'application/wasm'};
const server = http.createServer((q, r) => {
  const f = root + q.url.slice(1);
  if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); }
  r.writeHead(200, {'content-type': types[f.split('.').pop()]});
  r.end(fs.readFileSync(f));
}).listen(8099);
(async () => {
  fs.mkdirSync(shots, {recursive: true});
  const b = await chromium.launch(), at = 'http://127.0.0.1:8099/';
  const {defaultBrowserType, ...phone} = devices['iPhone 13'];
  let p = await (await b.newContext({...phone, javaScriptEnabled: false})).newPage();
  await p.goto(at + 'structs.decode.html');
  await p.screenshot({path: shots + 'nojs.png', fullPage: true});
  p = await (await b.newContext(phone)).newPage();
  p.setDefaultTimeout(4000);
  const errors = [];
  p.on('pageerror', e => { errors.push(e.message); console.log('page error:', e.stack); });
  p.on('console', m => m.type() === 'error' && errors.push(m.text()));
  await p.goto(at + 'structs.decode.html');
  await p.click('.run');
  await p.waitForTimeout(1100);
  console.log('during:', await p.textContent('.status'));
  await p.locator('.example').screenshot({path: shots + 'running.png'});
  await p.waitForSelector('.status.ok');
  console.log('after:', await p.textContent('.status'));
  await p.goto(at + 'repl.html');
  await p.waitForSelector('textarea');
  const put = (from, to) => p.evaluate(([from, to]) => {
    const a = document.querySelector('textarea'), i = a.value.indexOf(from);
    a.focus();
    a.value = a.value.replace(from, to);
    a.setSelectionRange(i + to.length, i + to.length);
    a.dispatchEvent(new Event('input'));
  }, [from, to]);
  const words = () => p.$$eval('.words li', l => l.map(x => x.textContent));
  const shown = async () => console.log(await p.textContent('.status'), '|', await p.textContent('.printed'), '|', await p.textContent('.messages'));
  await put('read.places[0]);', 'read.');
  console.log('words:', await words());
  await p.screenshot({path: shots + 'complete.png'});
  await p.keyboard.press('ArrowDown');
  await p.keyboard.press('Tab');
  await p.keyboard.type(');');
  await shown();
  await put('read.name', 'read.name');
  await put(', read.name);', ', read.places[1]);');
  await shown();
  await put('message, read)', 'mesage, read)');
  console.log('squiggle:', await p.textContent('.squiggle'));
  await shown();
  await p.screenshot({path: shots + 'squiggle.png'});
  await put('mesage', 'message');
  await put('7, "boiler"', '9, "Kühlschrank 😀"');
  await shown();
  await p.click('text=Reset');
  await put('std::string name;', 'std::string title;');
  console.log('struct changed:', await p.textContent('.status'), await p.$eval('textarea', a => a.value.includes('std::string name;')));
  await put('int main()', 'struct mine { int a; };\n\nint main()');
  console.log('struct written:', await p.textContent('.status'), '|', await p.textContent('.squiggle'));
  await p.waitForTimeout(1500);
  console.log('coloured after a change:', await p.$$eval('.source [class*=light]', all => all.length));
  await p.click('text=Reset');
  await put('int main()', 'enco');
  console.log('words:', await words());
  await p.waitForTimeout(300);
  await p.goto(at + 'schema.at_path.html');
  await p.waitForSelector('textarea');
  await put('places[1]', 'name');
  await p.click('.run');
  await p.waitForSelector('.status.ok');
  await shown();
  await put('CBOR_DEFINE_TYPE(sensor, 40100);', '');
  console.log('tag removed:', await p.textContent('.status'), await p.$eval('textarea', a => a.value.includes('CBOR_DEFINE_TYPE')));
  const links = new Set();
  for (const f of fs.readdirSync(root).filter(f => f.endsWith('.html')))
    for (const [, to] of fs.readFileSync(root + f, 'utf8').matchAll(/href="([^":#]+)/g)) links.add(to);
  console.log('links to nothing:', [...links].filter(to => !fs.existsSync(root + to)));
  await p.goto(at + 'examples.html');
  const t = Date.now();
  await p.click('#run-all + .bar button');
  await p.waitForSelector('#run-all + .bar .ok', {timeout: 60000});
  console.log(await p.textContent('#run-all + .bar .status'), Date.now() - t, 'ms');
  await p.screenshot({path: shots + 'all.png'});
  for (const width of [360, 720, 1200]) {
    await p.setViewportSize({width, height: 800});
    for (const f of fs.readdirSync(root).filter(f => f.endsWith('.html')).map(f => f.slice(0, -5))) {
      await p.goto(at + f + '.html');
      const over = await p.evaluate(() => document.documentElement.scrollWidth - innerWidth);
      if (over > 0) console.log('too wide:', f, width, over);
    }
  }
  await p.goto(at + 'structs.decode.html');
  await p.waitForSelector('.run');
  await p.screenshot({path: shots + 'desktop.png'});
  console.log('errors:', errors);
  await b.close();
  server.close();
})().catch(e => { console.log(e); process.exit(1); });
