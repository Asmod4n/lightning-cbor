// Every page is complete without this file. It turns the examples into editors that run the library.
// The system of the module: it has no files and an empty environment.
import editor_style from '../out/editor.txt';
const no_such_file = 8;
const system = {
  proc_exit: code => { throw new Error('the interpreter ended with ' + code); },
  environ_sizes_get: (count, size) => {
    const memory = new DataView(wasm.memory.buffer);
    memory.setUint32(count, 0, true);
    memory.setUint32(size, 0, true);
    return 0;
  },
  environ_get: () => 0,
  // Writes a floating-point number as text and gives its size.
  number: (value, place, size) => encoder.encodeInto(String(value), new Uint8Array(wasm.memory.buffer, place, size)).written,
};
let wasm = null;
// A phone loses its network in a tunnel, so the page asks again until the module is there.
async function fetched_module() {
  const longest_pause = 8000;
  for (let time = 500; ; time = Math.min(2 * time, longest_pause)) {
    try { return await WebAssembly.compileStreaming(fetch('interpreter.wasm', {priority: 'low'})); }
    catch (fault) { if (!(fault instanceof TypeError)) throw fault; }
    await Promise.race([wait(time), new Promise(done => addEventListener('online', done, {once: true}))]);
  }
}
async function load_the_interpreter() {
  const module = await fetched_module();
  const imports = {};
  for (const {module: from, name} of WebAssembly.Module.imports(module))
    (imports[from] ??= {})[name] = system[name] ?? (() => no_such_file);
  wasm = (await WebAssembly.instantiate(module, imports)).exports;
  wasm._initialize?.();
}
// The interpreter comes last: the browser has drawn the page and holds all of its files.
const page_is_complete = new Promise(done => document.readyState === 'complete' ? done() : addEventListener('load', done, {once: true}));
const page_is_drawn = page_is_complete.then(() => new Promise(done => requestAnimationFrame(() => setTimeout(done))));
const ready = page_is_drawn.then(load_the_interpreter);

const encoder = new TextEncoder(), decoder = new TextDecoder();
function ask(question, source) {
  const given = encoder.encode(source);
  const place = wasm.input(given.length);
  new Uint8Array(wasm.memory.buffer, place, given.length).set(given);
  wasm[question]();
  const answer = decoder.decode(new Uint8Array(wasm.memory.buffer, wasm.output(), wasm.output_size()));
  return answer.split('\x1e').slice(0, -1).map(record => record.split('\x1f').slice(0, -1));
}
function run(source) {
  const result = {printed: '', messages: '', steps: [], error: null};
  for (const [kind, a, b, c] of ask('run', source)) {
    if (kind === 'step') result.steps.push(+a);
    else if (kind === 'error') result.error = {begin: +a, end: +b, why: c};
    else result[kind] = a;
  }
  return result;
}

// Shiki with the grammar and the colours of Visual Studio Code.
// It works in a thread of its own, because its first answer takes long, and it is loaded when the reader taps a source.
let highlighter = null;
const waiting = new Map();
function load_the_highlighter() {
  if (highlighter) return;
  highlighter = new Worker('highlight.js', {type: 'module'});
  highlighter.addEventListener('message', ({data: {source, words}}) => {
    waiting.get(source)?.(words);
    waiting.delete(source);
  });
}
function colours_for(source) {
  load_the_highlighter();
  return new Promise(done => { waiting.set(source, done); highlighter.postMessage(source); });
}
// The words of a changed source until the highlighter answers: what did not change keeps its colours.
function carried_over(words, before, now) {
  const least = Math.min(before.length, now.length);
  let head = 0, tail = 0;
  while (head < least && before[head] === now[head]) head += 1;
  while (tail < least - head && before.at(-1 - tail) === now.at(-1 - tail)) tail += 1;
  const cut = (from, to) => {
    let place = 0;
    return words.flatMap(([kind, text]) => {
      const part = text.slice(Math.max(0, from - place), Math.max(0, to - place));
      place += text.length;
      return part ? [[kind, part]] : [];
    });
  };
  return [...cut(0, head), ['', now.slice(head, now.length - tail)], ...cut(before.length - tail, before.length)];
}

const sheet = new CSSStyleSheet();
sheet.replaceSync(editor_style);
document.adoptedStyleSheets = [sheet];
const pause = matchMedia('(prefers-reduced-motion: reduce)').matches ? 0 : 320;
const wait = time => new Promise(done => setTimeout(done, time));
const make = (name, properties, ...children) => {
  const element = Object.assign(document.createElement(name), properties);
  element.append(...children);
  return element;
};

function editor(example) {
  const source = example.querySelector('.source');
  const printed = example.querySelector('.printed'), messages = example.querySelector('.messages');
  const original = source.textContent;
  const expected = {printed: printed.textContent.trimEnd(), messages: messages.textContent.trimEnd()};
  const area = make('textarea', {value: original, spellcheck: false, id: example.id + '-source'});
  for (const [name, value] of [['aria-label', `C++ source of the example of ${example.dataset.function}`], ['aria-autocomplete', 'list'], ['aria-haspopup', 'listbox'], ['aria-controls', example.id + '-words'], ['aria-describedby', example.id + '-status'], ['autocapitalize', 'off'], ['autocomplete', 'off'], ['autocorrect', 'off']])
    area.setAttribute(name, value);
  const box = make('div', {className: 'editor'});
  const status = make('span', {className: 'status', textContent: 'Tap the code to change it.'});
  status.setAttribute('role', 'status');
  status.id = example.id + '-status';
  const start = make('button', {className: 'run', type: 'button', textContent: 'Run'});
  const reset = make('button', {type: 'button', textContent: 'Reset', hidden: true});
  const name = example.dataset.function;
  start.setAttribute('aria-label', `Run the example of ${name}`);
  reset.setAttribute('aria-label', `Reset the example of ${name}`);
  // The coloured source is a picture of the text in the editor, so a screen reader reads only the editor.
  source.setAttribute('aria-hidden', 'true');
  source.before(make('div', {className: 'bar'}, status, reset, start), box);
  box.append(source, area);
  const list = make('ul', {className: 'words', hidden: true, id: example.id + '-words'});
  list.setAttribute('role', 'listbox');
  list.setAttribute('aria-label', 'Words that fit here');
  box.append(list);
  let playing = 0, words = [], typed = '', chosen = 0;
  // The page came with the colours of the example.
  const coloured = [...source.querySelector('code').childNodes].map(node => [node.className ?? '', node.textContent]);
  let known = {source: original, words: coloured};
  const words_now = () => {
    if (area.value === original) return coloured;
    if (area.value !== known.source) known = {source: area.value, words: carried_over(known.words, known.source, area.value)};
    return known.words;
  };
  let last = original;

  // Draws the source again: the colours, the wavy line and an empty mark at the caret.
  function draw(error, caret = -1) {
    const lines = [make('div')];
    let place = 0, mark = null;
    const add = (text, kind) => {
      text.split('\n').forEach((part, i) => {
        if (i) { place += 1; lines.push(make('div')); }
        for (let rest = part; ;) {
          const at = encoder.encode(rest).length;
          const cuts = [caret, error?.begin, error?.end].filter(c => c > place && c < place + at);
          const size = cuts.length ? Math.min(...cuts) - place : at;
          const head = decoder.decode(encoder.encode(rest).slice(0, size));
          if (caret === place && !mark) lines.at(-1).append(mark = make('span'));
          if (head) {
            const inside = error && place >= error.begin && place < error.end;
            lines.at(-1).append(make('span', {className: (kind + (inside ? ' squiggle' : '')).trim(), textContent: head}));
          }
          place += size;
          if (caret === place && !mark) lines.at(-1).append(mark = make('span'));
          if (size === at) break;
          rest = rest.slice(head.length);
        }
      });
    };
    for (const [kind, text] of words_now()) add(text, kind);
    if (caret === place && !mark) lines.at(-1).append(mark = make('span'));
    source.replaceChildren(...lines);
    return mark;
  }
  const line_of = place => decoder.decode(encoder.encode(area.value).slice(0, place)).split('\n').length;
  function say(text, kind = '') {
    if (status.textContent !== text) status.textContent = text;
    status.className = ('status ' + kind).trim();
    area.setAttribute('aria-invalid', kind === 'wrong');
  }

  function check() {
    playing += 1;
    status.setAttribute('aria-live', 'polite');
    const result = run(area.value);
    printed.textContent = result.printed;
    messages.textContent = result.messages;
    reset.hidden = area.value === original;
    if (result.error) say(`Line ${line_of(result.error.begin)}: ${result.error.why}`, 'wrong');
    else say('Runs. The result is below.');
    return result;
  }

  // The interpreter ran the source; the page then shows each line with what it printed.
  async function play() {
    close();
    if (!wasm) say('The interpreter is loading.');
    await ready;
    const turn = ++playing, result = run(area.value);
    draw(null);
    printed.textContent = messages.textContent = '';
    reset.hidden = area.value === original;
    // A screen reader says the end of the run and not each line.
    status.setAttribute('aria-live', 'off');
    for (const step of result.steps) {
      source.querySelector('.runs')?.classList.remove('runs');
      const line = source.children[step];
      line.classList.add('runs');
      const {top, bottom} = line.getBoundingClientRect();
      if (top < 0 || bottom > innerHeight) line.scrollIntoView({block: 'center'});
      say(`Line ${step + 1} runs.`);
      await wait(pause);
      if (turn !== playing) return false;
    }
    status.setAttribute('aria-live', 'polite');
    source.querySelector('.runs')?.classList.remove('runs');
    printed.textContent = result.printed;
    messages.textContent = result.messages;
    if (result.error) {
      draw(result.error);
      say(`Line ${line_of(result.error.begin)}: ${result.error.why}`, 'wrong');
      return false;
    }
    if (area.value !== original) { say(`Done. The result is ${result.printed}`, 'ok'); return true; }
    const same = result.printed.trimEnd() === expected.printed && result.messages.trimEnd() === expected.messages;
    if (same) say(`\u2713 Checked: the result is ${result.printed}, as on the page.`, 'ok');
    else say('The result is not the one on the page.', 'wrong');
    return same;
  }

  function close() {
    list.hidden = true;
    words = [];
    area.removeAttribute('aria-activedescendant');
  }
  function choose(i) {
    chosen = (i + words.length) % words.length;
    [...list.children].forEach((item, k) => item.setAttribute('aria-selected', k === chosen));
    list.children[chosen].scrollIntoView({block: 'nearest'});
    area.setAttribute('aria-activedescendant', list.children[chosen].id);
  }
  function insert(word) {
    const from = area.selectionStart - typed.length;
    area.setRangeText(word, from, area.selectionStart, 'end');
    close();
    typing();
  }
  async function typing() {
    last = area.value;
    await ready;
    if (area.value !== original)
      colours_for(area.value).then(words => {
        if (area.value !== last) return;
        known = {source: last, words};
        draw(run(last).error);
      });
    const result = check();
    const head = area.value.slice(0, area.selectionStart);
    const caret = encoder.encode(head).length;
    const is_at_the_end_of_a_word = area.selectionStart === area.selectionEnd && !/^\w/.test(area.value.slice(area.selectionStart));
    const [first, ...rest] = is_at_the_end_of_a_word ? ask('complete', head) : [];
    const mark = draw(result.error, caret);
    if (!rest.length) return close();
    typed = first[0] ?? '';
    words = rest.map(([word]) => word);
    list.replaceChildren(...words.map((word, i) => {
      const item = make('li', {textContent: word, id: `${example.id}-word-${i}`});
      item.setAttribute('role', 'option');
      item.addEventListener('pointerdown', event => { event.preventDefault(); });
      item.addEventListener('click', () => insert(word));
      return item;
    }));
    list.hidden = false;
    const at = mark.getBoundingClientRect(), frame = box.getBoundingClientRect();
    list.style.top = at.bottom - frame.top + 4 + 'px';
    list.style.left = Math.max(6, Math.min(at.left - frame.left, frame.width - list.offsetWidth - 6)) + 'px';
    choose(0);
  }
  area.addEventListener('input', typing);
  // The interpreter comes first: on a slow line the two would share the rate.
  area.addEventListener('focus', () => ready.then(load_the_highlighter));
  area.addEventListener('blur', close);
  area.addEventListener('keydown', event => {
    if (event.key === 'Enter' && (event.ctrlKey || event.metaKey)) { event.preventDefault(); play(); return; }
    if (list.hidden) return;
    if (event.key === 'ArrowDown') choose(chosen + 1);
    else if (event.key === 'ArrowUp') choose(chosen - 1);
    else if (event.key === 'Enter' || event.key === 'Tab') insert(words[chosen]);
    else if (event.key === 'Escape') close();
    else return;
    event.preventDefault();
  });
  start.addEventListener('click', play);
  reset.addEventListener('click', () => { area.value = last = original; draw(null); ready.then(check); });
  draw(null);
  return {play, reset};
}

const editors = [...document.querySelectorAll('.example')].map(editor);
const all = document.getElementById('run-all');
if (all) {
  const button = make('button', {className: 'run', type: 'button', textContent: 'Run every example'});
  const status = make('span', {className: 'status'});
  status.setAttribute('role', 'status');
  all.after(make('div', {className: 'bar'}, status, button));
  button.addEventListener('click', async () => {
    button.disabled = true;
    let good = 0;
    for (const one of editors) {
      if (!one.reset.hidden) one.reset.click();
      status.className = 'status';
      status.textContent = `Example ${good + 1} of ${editors.length} runs.`;
      if (!await one.play()) break;
      good += 1;
    }
    status.className = 'status ' + (good === editors.length ? 'ok' : 'wrong');
    status.textContent = good === editors.length ? `\u2713 All ${good} examples are checked.` : `${good} of ${editors.length} examples are checked.`;
    button.disabled = false;
    status.scrollIntoView({block: 'center'});
  });
}
