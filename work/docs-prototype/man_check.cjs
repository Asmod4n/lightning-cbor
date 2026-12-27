// The page of each man page shows letter for letter what mandoc prints; then two pictures.
const {chromium, devices} = require('playwright'); const fs = require('fs');
(async () => { const b = await chromium.launch(); const {defaultBrowserType, ...phone} = devices['iPhone 13'];
const p = await (await b.newContext({...phone, javaScriptEnabled: false})).newPage(), w = await b.newPage({viewport: {width: 1200, height: 900}});
for (const [id, n] of fs.readdirSync(__dirname + '/out/screens').filter(f => f.endsWith('.wide')).map(f => f.slice(0, -7)).map(n => [n.replace('cbor::', '').replace('::', '.'), n])) {
  const url = 'file://' + __dirname + '/out/site/' + id + '.3.html'; await p.goto(url); await w.goto(url);
  for (const s of ['wide', 'narrow']) { const plain = fs.readFileSync(`${__dirname}/out/screens/${n}.3.${s}`, 'utf8').replace(/.\x08/gu, '');
    console.log(id, s, (await p.$eval('.screen.' + s, e => e.textContent.trimEnd())) === plain.trimEnd(), 'longest line', Math.max(...plain.split('\n').map(l => [...l].length))); }
  if (id === 'schema.at_path') { await p.screenshot({path: __dirname + '/out/shots/man_phone.png', fullPage: true}); await w.screenshot({path: __dirname + '/out/shots/man_wide.png'}); 
   await p.goto('file://' + __dirname + '/out/site/schema.at_path.html'); await p.screenshot({path: __dirname + '/out/shots/switch.png'}); }
} await b.close(); })();
