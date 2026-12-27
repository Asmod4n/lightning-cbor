// Colours C++ as Visual Studio Code does: its grammar and its two default themes, through Shiki.
import {createHighlighterCoreSync} from 'shiki/core';
import {createJavaScriptRegexEngine} from 'shiki/engine/javascript';
import cpp from '@shikijs/langs/cpp';
import light from '@shikijs/themes/light-plus';
import dark from '@shikijs/themes/dark-plus';

const colours_of = theme => {
  const all = [theme.colors?.['editor.foreground'], ...theme.tokenColors.map(rule => rule.settings.foreground)];
  return [...new Set(all.filter(Boolean).map(colour => colour.toUpperCase()))];
};
const themes = {light: colours_of(light), dark: colours_of(dark)};
const highlighter = createHighlighterCoreSync({themes: [light, dark], langs: [cpp], engine: createJavaScriptRegexEngine()});

// The words of a source: each is the classes of its colours and its text.
export function words_of(source) {
  const lines = highlighter.codeToTokensWithThemes(source, {lang: 'cpp', themes: {light: 'light-plus', dark: 'dark-plus'}});
  const words = [];
  lines.forEach((line, i) => {
    if (i) words.push(['', '\n']);
    for (const {content, variants} of line) {
      const classes = Object.keys(themes).map(name => name + themes[name].indexOf(variants[name].color.toUpperCase())).join(' ');
      words.push([content.trim() ? classes : '', content]);
    }
  });
  return words;
}
export function style_sheet() {
  const rules = Object.entries(themes).flatMap(([name, colours]) => colours.map((colour, i) => `.${name}${i} { --${name}: ${colour}; }`));
  return [...rules, '[class*=light][class*=dark] { color: light-dark(var(--light), var(--dark)); }'].join('\n') + '\n';
}

// As the thread of a page it answers each source with its words.
if (typeof WorkerGlobalScope !== 'undefined' && self instanceof WorkerGlobalScope)
  addEventListener('message', ({data: source}) => postMessage({source, words: words_of(source)}));
