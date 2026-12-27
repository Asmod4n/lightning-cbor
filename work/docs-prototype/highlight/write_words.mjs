// Writes the coloured words of each example and of each declaration, and the style sheets of the colours. A page names
// a pair of colours by one letter, and a word in the colour of plain text has no name, so a page stays small. The
// highlighter in the browser can answer any pair, and names it by its two numbers; that style sheet comes later.
// usage: node write_words.mjs <directory of the examples> <output directory>
import fs from 'node:fs';
import path from 'node:path';
import {style_sheet, words_of} from '../vendor/highlight.js';
const [examples, out] = process.argv.slice(2);
const letters = new Map(), plain = 'light0 dark0';
const letter = kind => {
  if (kind === '' || kind === plain) return '';
  if (!letters.has(kind)) letters.set(kind, String.fromCharCode('a'.charCodeAt(0) + letters.size));
  return letters.get(kind);
};
const write = (file, source) =>
  fs.writeFileSync(path.join(out, file + '.words'), words_of(source).map(([kind, text]) => `${letter(kind)}\x1f${text}\x1e`).join(''));
for (const file of fs.readdirSync(examples)) write(path.parse(file).name + '.example', fs.readFileSync(path.join(examples, file), 'utf8').trimEnd());
for (const file of fs.readdirSync(out).filter(file => file.endsWith('.declaration'))) write(file, fs.readFileSync(path.join(out, file), 'utf8'));
const all = style_sheet(), colour_of = name => all.match(new RegExp(`\\.${name} \\{ --\\w+: (#\\w+)`))[1];
fs.writeFileSync(path.join(out, 'all_colours.css'), all);
fs.writeFileSync(path.join(out, 'colours.css'), [...letters].map(([kind, name]) => `.${name} { color: light-dark(${kind.split(' ').map(colour_of).join(', ')}); }\n`).join(''));
