'use strict';

const $ = id => document.getElementById(id);
const localeKey = 'recvx-native.site.language';
const supported = Object.keys(translations);

// Keep regional choices aligned with the installer and launcher.
function matchLocale(tag) {
  if (typeof tag !== 'string' || !tag.trim()) return null;
  const normalized = tag.trim().replaceAll('_', '-');
  let lang, script, region;
  if (typeof Intl.Locale === 'function') {
    try {
      ({language: lang, script, region} = new Intl.Locale(normalized));
    } catch {
      return null;
    }
  } else {
    const parts = normalized.toLowerCase().split('-');
    lang = parts.shift();
    if (parts[0]?.length === 4) script = parts.shift();
    region = parts[0];
  }
  script = script?.toLowerCase();
  region = region?.toLowerCase();
  if (lang === 'zh') {
    if (script === 'hans') return 'zh-CN';
    return script === 'hant' || ['tw', 'hk', 'mo'].includes(region) ? 'zh-TW' : 'zh-CN';
  }
  if (lang === 'es') return !region || region === 'es' || region === 'gq' ? 'es' : 'es-419';
  if (lang === 'pt') return region === 'pt' ? 'pt-PT' : 'pt-BR';
  return supported.includes(lang) ? lang : null;
}

function systemLocale() {
  for (const tag of [...(navigator.languages || []), navigator.language]) {
    const code = matchLocale(tag);
    if (code) return code;
  }
  return matchLocale(Intl.DateTimeFormat().resolvedOptions().locale) || 'en';
}

function savedLocale() {
  try { return matchLocale(localStorage.getItem(localeKey)); }
  catch { return null; }
}

const requested = new URLSearchParams(location.search).get('lang');
let choice = requested === 'auto' ? null : matchLocale(requested) || savedLocale();
let language, text;
let verified = '';
const packs = [['text'], ['ui', 'textures'], ['movies'], ['audio'], ['dc-hd']];
const sizes = {text: 5004025, ui: 320519843, textures: 33327221, movies: 4724944989, audio: 191883, 'dc-hd': 4250713};
const checked = new Set();

function size(bytes) {
  const [value, digits, unit] = bytes >= 1e9 ? [bytes / 1e9, 2, 'GB']
    : bytes >= 1e6 ? [bytes / 1e6, 1, 'MB'] : [Math.ceil(bytes / 1000), 0, 'KB'];
  return value.toLocaleString(language, {minimumFractionDigits: digits, maximumFractionDigits: digits}) + ' ' + unit;
}

function el(tag, value = '') {
  const element = document.createElement(tag);
  element.textContent = value;
  return element;
}

function pick() {
  const files = [...checked].flatMap(i => packs[i]);
  $('total').textContent = size(files.reduce((s, k) => s + sizes[k], 0));
  const names = files.map(n => 'recvx-' + n + '-v1.0.' + (n === 'text' ? 9 : 0) + '.zip');
  $('selected').replaceChildren();
  if (names.length) {
    const list = el('div', names.join('\n'));
    list.dir = 'ltr';
    $('selected').append(list);
    if (checked.has(4)) $('selected').append(el('div', text.dc));
  } else {
    $('selected').textContent = text.none;
  }
}

function makeOption(code) {
  const option = el('option', translations[code].name);
  option.value = code;
  option.lang = code;
  option.dir = code === 'ar' ? 'rtl' : 'ltr';
  return option;
}

const auto = el('option');
auto.value = 'auto';
$('lang').replaceChildren(auto, ...supported.map(makeOption));

function renderGuide() {
  const guide = playerGuides[language];
  const panel = $('field-guide');
  const expanded = [...panel.querySelectorAll('details')].map(d => d.open);
  panel.replaceChildren(el('h3', guide.heading), el('p', guide.intro));
  guide.sections.forEach((group, i) => {
    const details = el('details');
    details.open = Boolean(expanded[i]);
    const heading = el('summary');
    const index = el('small', String(i + 1).padStart(2, '0'));
    index.dir = 'ltr';
    heading.append(index, el('span', group.title));
    const body = el('div');
    body.className = 'topics';
    for (const [title, content] of group.items) {
      const topic = el('div');
      topic.append(el('h4', title), el('p', content));
      body.append(topic);
    }
    details.append(heading, body);
    if (i === 1) {
      const [columns, ...bindings] = guide.bindings;
      const table = el('table');
      table.createCaption().textContent = columns[0];
      const header = table.createTHead().insertRow();
      for (const title of columns) {
        const cell = el('th', title);
        cell.scope = 'col';
        header.append(cell);
      }
      const rows = table.createTBody();
      for (const [label, classic, modern] of bindings) {
        const row = rows.insertRow();
        const name = el('th', label);
        name.scope = 'row';
        row.append(name);
        for (const value of [classic, modern]) {
          const cell = row.insertCell();
          cell.dir = 'ltr';
          cell.textContent = value;
        }
      }
      details.append(el('p', guide.keyHelp), table);
    }
    panel.append(details);
  });
  $('read-guide').textContent = guide.label + ' ↗';
  $('read-guide').href = $('guide').href;
}

function render() {
  const system = systemLocale();
  language = choice || system;
  text = translations[language];
  const root = document.documentElement;
  root.lang = language;
  root.dir = language === 'ar' ? 'rtl' : 'ltr';
  document.title = 'RECVX Native · ' + text.title;
  document.querySelector('meta[name="description"]').content = text.intro + ' ' + text.need;
  const name = translations[system].name;
  const short = name.length > 11 ? system.toUpperCase() : name;
  auto.textContent = choice ? text.auto : text.auto + ' · ' + short;
  $('lang').value = choice || 'auto';
  $('lang').setAttribute('aria-label', text.language);
  $('lang').title = text.auto + ' · ' + translations[system].name;
  document.querySelectorAll('[data-i]').forEach(e => e.textContent = text[e.dataset.i]);
  $('guide').href = 'https://github.com/alexpad308/recvx-native/blob/main/docs/README.' + language + '.md';
  renderGuide();
  $('status').textContent = text[verified] || '';
  $('steps').replaceChildren(...[1, 2, 3].map(s => el('li', text['s' + s])));
  const open = [...$('questions').children].map(q => q.open);
  $('cards').replaceChildren();
  $('questions').replaceChildren();
  for (let i = 1; i <= 3; i++) {
    const card = el('article');
    const index = el('small', '0' + i + ' / 03');
    index.dir = 'ltr';
    card.append(index, el('h3', text['c' + i]), el('p', text['b' + i]));
    $('cards').append(card);
    const question = el('details');
    question.open = Boolean(open[i - 1]);
    question.append(el('summary', text['q' + i]), el('p', text['a' + i]));
    $('questions').append(question);
  }
  $('options').replaceChildren(...packs.map((names, i) => {
    const label = el('label');
    const input = el('input');
    input.type = 'checkbox';
    input.checked = checked.has(i);
    input.onchange = () => {
      if (input.checked) checked.add(i);
      else checked.delete(i);
      pick();
    };
    const amount = el('small', size(names.reduce((v, k) => v + sizes[k], 0)));
    amount.dir = 'ltr';
    label.append(input, el('span', text['o' + i]), amount);
    return label;
  }));
  pick();
}

$('lang').onchange = e => {
  choice = e.target.value === 'auto' ? null : e.target.value;
  const url = new URL(location.href);
  if (choice) url.searchParams.set('lang', choice);
  else url.searchParams.delete('lang');
  try {
    if (choice) localStorage.setItem(localeKey, choice);
    else localStorage.removeItem(localeKey);
  } catch { /* Storage may be disabled in a private window. */ }
  history.replaceState(null, '', url);
  render();
};
window.addEventListener('languagechange', () => {
  if (!choice) render();
});

$('verify').onclick = () => $('input').click();
$('input').onchange = async e => {
  const file = e.target.files[0];
  if (!file) return;
  $('verify').disabled = true;
  verified = 'checking';
  $('status').textContent = text.checking;
  try {
    let matches = false;
    if (file.size === 186943586) {
      const hash = await crypto.subtle.digest('SHA-256', await file.arrayBuffer());
      const hex = Array.from(new Uint8Array(hash), b => b.toString(16).padStart(2, '0')).join('');
      matches = hex === document.querySelector('#install code').textContent;
    }
    verified = matches ? 'good' : 'bad';
  } catch {
    verified = 'fail';
  }
  $('status').textContent = text[verified];
  $('verify').disabled = false;
  e.target.value = '';
};
render();
