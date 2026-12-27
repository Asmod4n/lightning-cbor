// Writes the coloured words of each example and of each declaration, and the style sheet of the colours.
// usage: node write_words.mjs <directory of the examples> <output directory>
import fs from 'node:fs';
import path from 'node:path';
import {style_sheet, words_of} from '../vendor/highlight.js';
const [examples, out] = process.argv.slice(2);
const write = (file, source) =>
  fs.writeFileSync(path.join(out, file + '.words'), words_of(source).map(([kind, text]) => `${kind}\x1f${text}\x1e`).join(''));
for (const file of fs.readdirSync(examples)) write(path.parse(file).name + '.example', fs.readFileSync(path.join(examples, file), 'utf8'));
for (const file of fs.readdirSync(out).filter(file => file.endsWith('.declaration'))) write(file, fs.readFileSync(path.join(out, file), 'utf8'));
fs.writeFileSync(path.join(out, 'site', 'vscode.css'), style_sheet());
