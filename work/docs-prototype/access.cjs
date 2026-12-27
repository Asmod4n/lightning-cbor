// Checks that a person who does not see, or who has no mouse, can use every page: WCAG 2.2, level AA.
const {chromium, devices} = require('playwright'); const http = require('http'), fs = require('fs');
const root = __dirname + '/out/site/', types = {html: 'text/html', js: 'text/javascript', wasm: 'application/wasm'};
const server = http.createServer((q, r) => { const f = root + q.url.slice(1).split('#')[0]; if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); }
  r.writeHead(200, {'content-type': types[f.split('.').pop()]}); r.end(fs.readFileSync(f)); }).listen(0);
let faults = 0; const fault = (...what) => { ++faults; console.log('fault:', ...what); };
const in_the_page = () => { const found = [];
  const shown = e => e.checkVisibility({visibilityProperty: true});
  // 1.4.3: the contrast of each text with what is behind it
  const canvas = new OffscreenCanvas(1, 1).getContext('2d', {willReadFrequently: true});
  const rgb = c => { canvas.clearRect(0, 0, 1, 1); canvas.fillStyle = c; canvas.fillRect(0, 0, 1, 1); const d = canvas.getImageData(0, 0, 1, 1).data; return [...d]; };
  const light = c => { const [r, g, b] = c.map(v => (v /= 255) <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4); return .2126 * r + .7152 * g + .0722 * b; };
  const seen = new Set(), walk = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  while (walk.nextNode()) { const e = walk.currentNode.parentElement; if (!walk.currentNode.data.trim() || !shown(e) || e.closest('.skip, script, style, textarea')) continue;
    let behind = e, c; while (behind && (c = rgb(getComputedStyle(behind).backgroundColor))[3] === 0) behind = behind.parentElement;
    if (!behind) c = [255, 255, 255, 255];
    const s = getComputedStyle(e), a = light(rgb(s.color)), b = light(c), ratio = (Math.max(a, b) + .05) / (Math.min(a, b) + .05);
    const size = parseFloat(s.fontSize), large = size >= 24 || (size >= 18.66 && s.fontWeight >= 700), key = s.color + c;
    if (ratio < (large ? 3 : 4.5) && !seen.has(key)) { seen.add(key); found.push(`contrast ${ratio.toFixed(2)} of "${walk.currentNode.data.trim().slice(0, 20)}"`); } }
  // 1.3.1, 2.4.6: one first heading, and no level is left out
  const levels = [...document.querySelectorAll('h1, h2, h3, h4')].map(h => +h.tagName[1]);
  if (levels.filter(l => l === 1).length !== 1 || levels[0] !== 1 || levels.some((l, i) => i && l > levels[i - 1] + 1)) found.push('headings ' + levels);
  // 4.1.2: an id stands once, and what names an id finds it
  const ids = [...document.querySelectorAll('[id]')].map(e => e.id); if (new Set(ids).size !== ids.length) found.push('an id stands twice');
  for (const e of document.querySelectorAll('[aria-controls], [aria-describedby], [aria-activedescendant]')) for (const n of ['aria-controls', 'aria-describedby', 'aria-activedescendant']) if (e.hasAttribute(n) && !document.getElementById(e.getAttribute(n))) found.push(n + ' names nothing');
  // 2.5.8: the least size of a target, except a link in a sentence
  for (const e of document.querySelectorAll('a, button')) { const {width, height} = e.getBoundingClientRect(); if (shown(e) && !e.closest('p:not(.views), .skip') && (width < 24 || height < 24)) found.push(`target ${width | 0}x${height | 0} "${e.textContent}"`); }
  if (!document.documentElement.lang || !document.title) found.push('no language or no title');
  for (const l of ['main', 'nav', 'header', 'footer']) if (document.querySelectorAll(l).length !== 1) found.push('not one ' + l);
  return found; };
(async () => { const b = await chromium.launch(), at = `http://127.0.0.1:${server.address().port}/`; const {defaultBrowserType, ...phone} = devices['iPhone 13'];
  const files = fs.readdirSync(root).filter(f => f.endsWith('.html')), asked = new Set();
  await Promise.all([['light', true], ['dark', true], ['light', false]].map(async ([colorScheme, javaScriptEnabled]) => { const c = await b.newContext({...phone, colorScheme, javaScriptEnabled}), p = await c.newPage(), cdp = await c.newCDPSession(p);
    p.on('request', q => asked.add(new URL(q.url()).origin));
    p.on('response', async r => { if (r.request().resourceType() === 'font') fault('a font is loaded', r.url()); });
    for (const f of files) { await p.goto(at + f); if (javaScriptEnabled && await p.$('.example')) await p.waitForSelector('.run');
      for (const x of await p.evaluate(in_the_page)) fault(f, colorScheme, javaScriptEnabled ? '' : 'without JavaScript', x);
      const {nodes} = await cdp.send('Accessibility.getFullAXTree');
      for (const n of nodes) if (!n.ignored && ['link', 'button', 'textbox', 'navigation', 'listbox'].includes(n.role?.value) && !n.name?.value) fault(f, 'has no name for a screen reader:', n.role.value);
    } await c.close(); }));
  // 1.4.10, 1.4.4: at the width of 320 nothing moves sideways, also with a letter of twice the size
  { const p = await b.newPage({viewport: {width: 320, height: 640}}); for (const f of files) { await p.goto(at + f); for (const [width, size] of [[320, '100%'], [320, '200%'], [740, '100%'], [1200, '100%']]) { await p.setViewportSize({width, height: 640}); const over = await p.evaluate(s => { document.documentElement.style.fontSize = s; return document.documentElement.scrollWidth - innerWidth; }, size); if (over > 0) fault(f, 'too wide by', over, 'at', width, size); } } await p.close(); }
  // 2.1.1, 2.1.2, 2.4.1, 2.4.7: the whole example with the keyboard alone
  { const p = await b.newPage({reducedMotion: 'reduce'}); await p.goto(at + 'structs.decode.html'); await p.waitForSelector('.run');
    const here = () => p.evaluate(() => { const e = document.activeElement, s = getComputedStyle(e); return {what: e.getAttribute('aria-label') ?? e.textContent.slice(0, 40), seen: s.outlineStyle !== 'none' || e.matches('textarea'), id: e.id}; });
    await p.keyboard.press('Tab'); console.log('first stop:', (await here()).what); await p.keyboard.press('Enter'); if ((await here()).id !== 'content') fault('the link over the navigation does not move the focus');
    const stops = []; for (let i = 0; i < 12; ++i) { await p.keyboard.press('Tab'); const h = await here(); if (h.what === undefined || !h.what) break; stops.push(h.what); if (!h.seen) fault('the focus is not seen on', h.what); if (await p.evaluate(() => document.activeElement.matches('textarea'))) { await p.keyboard.press('Tab'); stops.push((await here()).what); if (await p.evaluate(() => document.activeElement.matches('textarea'))) fault('the keyboard cannot leave the editor'); break; } }
    console.log('stops:', stops.join(' | '));
    await p.focus('textarea'); await p.keyboard.press('Control+End'); await p.keyboard.press('Backspace');
    await p.keyboard.type('.'); await p.waitForTimeout(400); 
    console.log('list:', await p.$eval('textarea', t => [t.getAttribute('aria-activedescendant'), t.getAttribute('aria-invalid')].join(' ')), await p.$$eval('.words li', l => l.map(x => x.textContent + ' ' + x.getAttribute('aria-selected'))));
    await p.keyboard.press('Escape'); if (await p.isVisible('.words')) fault('Escape does not close the list');
    await p.focus('text=Reset'); await p.keyboard.press('Enter'); await p.focus('textarea'); await p.keyboard.press('Control+Enter'); await p.waitForSelector('.status.ok');
    const cdp = await p.context().newCDPSession(p), {nodes} = await cdp.send('Accessibility.getFullAXTree');
    console.log('a screen reader hears:', nodes.filter(n => !n.ignored && ['status', 'textbox', 'button', 'group'].includes(n.role?.value)).map(n => `${n.role.value} "${n.name?.value ?? ''}"`).join(', '), '|', await p.textContent('[role=status]')); }
  console.log('asked only the server of the page:', [...asked].length === 1, '| faults:', faults); await b.close(); server.close(); process.exit(faults ? 1 : 0); })().catch(e => { console.log(e); process.exit(1); });
