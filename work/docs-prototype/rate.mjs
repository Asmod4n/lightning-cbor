// Lighthouse, category accessibility, for one page of each kind; and the rules of axe-core, with those that Lighthouse
// leaves out, for every page in light and dark and while the editor is used. usage: node rate.mjs <directory of lighthouse>
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import {createRequire} from 'node:module'; import {pathToFileURL} from 'node:url';
const modules = path.resolve(process.argv[2], 'node_modules'), root = path.resolve('out/site') + '/';
const {default: lighthouse} = await import(pathToFileURL(modules + '/lighthouse/core/index.js'));
const {chromium} = createRequire(import.meta.url)('playwright');
const types = {html: 'text/html', js: 'text/javascript', wasm: 'application/wasm'};
const s = http.createServer((q, r) => { const f = root + q.url.slice(1); if (!fs.existsSync(f)) { r.writeHead(404); return r.end(); } r.writeHead(200, {'content-type': types[f.split('.').pop()]}); r.end(fs.readFileSync(f)); }).listen(0);
const at = `http://127.0.0.1:${s.address().port}/`;
{ const b = await chromium.launch({args: ['--remote-debugging-port=9333']});
  for (const f of ['index', 'benchmarks', 'structs', 'examples', 'repl', 'schema.at_path', 'schema.at_path.3']) {
    const {lhr} = await lighthouse(at + f + '.html', {port: 9333, onlyCategories: ['accessibility', 'best-practices', 'seo'], logLevel: 'silent'});
    const low = Object.values(lhr.audits).filter(a => a.score !== null && a.score < 1 && a.scoreDisplayMode !== 'informative').map(a => a.id);
    console.log(f, Object.values(lhr.categories).map(c => `${c.title} ${Math.round(c.score * 100)}`).join(', '), low.join(' ')); }
  await b.close(); }
{ const axe = fs.readFileSync(modules + '/axe-core/axe.min.js', 'utf8'), b = await chromium.launch(), found = new Map(); let pages = 0;
  const look = async (p, where) => { ++pages; await p.evaluate(axe); const {violations, incomplete} = await p.evaluate(() => axe.run(document, {runOnly: ['wcag2a', 'wcag2aa', 'wcag21a', 'wcag21aa', 'wcag22aa', 'wcag2aaa', 'best-practice']}));
    for (const [kind, all] of [['fault', violations], ['to look at', incomplete]]) for (const v of all) { const k = `${kind}: ${v.id} (${v.impact}; ${v.tags.filter(t => /^wcag2|best/.test(t))[0]}) ${v.help}`; found.set(k, [...(found.get(k) ?? []), `${where} ${v.nodes[0].target} ${v.nodes[0].any[0]?.message ?? ''}`]); } };
  await Promise.all(['light', 'dark'].map(async colorScheme => { const p = await b.newPage({colorScheme, viewport: {width: 390, height: 800}, reducedMotion: 'reduce'});
    for (const f of fs.readdirSync(root).filter(f => f.endsWith('.html'))) { await p.goto(at + f); if (await p.$('.example')) await p.waitForSelector('.run'); await look(p, `${colorScheme} ${f}`); }
    await p.goto(at + 'repl.html'); await p.click('.run'); await p.waitForSelector('.status.ok'); await look(p, colorScheme + ' after a run');
    await p.focus('textarea'); await p.keyboard.press('Control+End'); await p.keyboard.type('\ncbor::'); await p.waitForSelector('.words li'); await look(p, colorScheme + ' with the list of words'); }));
  console.log(pages, 'states read by axe-core'); for (const [k, v] of found) console.log(k, '|', v.length, 'times, first', v[0].slice(0, 220)); await b.close(); }
s.close(); process.exit(0);
