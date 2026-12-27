// The page of each man page shows letter for letter what mandoc prints; then two pictures.
const {chromium, devices} = require('playwright'); const fs = require('fs');
(async () => { const b = await chromium.launch(); const {defaultBrowserType, ...phone} = devices['iPhone 13'];
const p = await (await b.newContext({...phone, javaScriptEnabled: false})).newPage(), w = await b.newPage({viewport: {width: 1200, height: 900}});
for (const [id, n] of [['encode', 'cbor::structs::encode'], ['decode', 'cbor::structs::decode'], ['at_path', 'cbor::structs::at_path'], ['doc_end', 'cbor::doc_end']]) {
  const url = 'file://' + __dirname + '/out/site/' + id + '.3.html'; await p.goto(url); await w.goto(url);
  for (const s of ['wide', 'narrow']) { const plain = fs.readFileSync(`${__dirname}/out/screens/${n}.3.${s}`, 'utf8').replace(/.\x08/gu, '');
    console.log(id, s, (await p.$eval('.screen.' + s, e => e.textContent.trimEnd())) === plain.trimEnd(), 'longest line', Math.max(...plain.split('\n').map(l => [...l].length))); }
  if (id === 'decode') { await p.screenshot({path: __dirname + '/out/shots/man_phone.png', fullPage: true}); await w.screenshot({path: __dirname + '/out/shots/man_wide.png'}); 
   await p.goto('file://' + __dirname + '/out/site/decode.html'); await p.screenshot({path: __dirname + '/out/shots/switch.png'}); }
} await b.close(); })();
