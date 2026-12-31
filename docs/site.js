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
const packs = [['text'], ['ui', 'textures'], ['movies'], ['audio'], ['dc-hd'], ['hd-textures']];
const packNames = {"audio": "recvx-audio-v1.0.0.zip", "textures": "recvx-textures-v1.0.0.zip", "ui": "recvx-ui-v1.0.0.zip", "dc-hd": "recvx-dc-hd-v1.0.0.zip", "hd-textures": "recvx-hd-textures-v1.2.0.zip", "text": "recvx-text-v1.0.69.zip", "movies": "recvx-movies-v1.0.0.zip"};
const sizes = {"audio": 191883, "textures": 33327221, "ui": 320519843, "dc-hd": 4250713, "hd-textures": 5942603562, "text": 5004014, "movies": 4724944989};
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
  const names = files.map(n => packNames[n]);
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
  if (typeof playerGuides !== 'undefined' && playerGuides[language]) renderGuide();
  else $('read-guide').href = $('guide').href;
  $('status').textContent = text[verified] || '';
  $('steps').replaceChildren(...[2, 3].map(s => el('li', text['s' + s])));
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
  if (typeof archiveUI !== 'undefined') renderExtra();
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
    if (file.size === 187155500) {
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

// UI, browser tools and external services stay independent of game files.
const ui = () => archiveUI[language] || archiveUI.en;
const press = (label, action, on) => {
  const b = el('button', label);
  b.type = 'button';
  b.onclick = action;
  if (on !== undefined) b.setAttribute('aria-pressed', String(on));
  return b;
};
const tagged = (tag, cls) => {
  const n = el(tag);
  n.className = cls;
  return n;
};
function switches(list, value, action) {
  const bar = tagged('div', 'switch');
  for (const [id, label] of list) {
    const b = press(label, () => {
      for (const item of bar.children) item.setAttribute('aria-pressed', String(b === item));
      action(id);
    }, value === id);
    bar.append(b);
  }
  return bar;
}

// Only send a fixed path, recognized source, language and named actions.
// No third-party JavaScript runs with access to local files on this page.
const liveDomain = ['recvx.com', 'www.recvx.com'].includes(location.hostname);
const optKey = 'recvx.analytics.disabled';
const protectedMode = Boolean(navigator.globalPrivacyControl || navigator.doNotTrack === '1');
let metricsAllowed = !protectedMode;
try { metricsAllowed = metricsAllowed && localStorage.getItem(optKey) !== 'yes'; } catch { metricsAllowed = false; }
function metric(name, channel) {
  if (!metricsAllowed || !liveDomain) return;
  try {
    const payload = {hostname:'recvx.com', website:'0abe5b35-397a-4835-b5c4-df6bdf734eb4',
      language, title:'RECVX Native', url:'/', referrer:''};
    if (document.referrer) {
      const host = new URL(document.referrer).hostname;
      const domains = ['bilibili.com','gitee.com','github.com','youtube.com','reddit.com','google.com','bing.com','baidu.com','x.com'];
      const match = domains.find(d => host === d || host.endsWith('.' + d));
      if (match) payload.referrer = 'https://' + match + '/';
    }
    if (name) {
      payload.name = name;
      payload.data = {version:'1.0.69', locale:language};
      if (channel) payload.data.channel = channel;
    }
    fetch('https://gateway.umami.is/api/send', {
      method:'POST', credentials:'omit', referrerPolicy:'no-referrer', keepalive:true,
      headers:{'Content-Type':'application/json'}, body:JSON.stringify({type:'event',payload})
    }).catch(() => {});
  } catch { /* Statistics never block page controls or downloads. */ }
}
function privacy() {
  const [title, desc, more] = ui().privacy;
  const label = el('label'), box = el('input'), privacyLink = el('a',more + ' ↗');
  privacyLink.href = 'https://umami.is/privacy';
  box.type = 'checkbox';
  box.disabled = Boolean(protectedMode);
  box.checked = metricsAllowed;
  box.onchange = () => {
    metricsAllowed = box.checked && !protectedMode;
    try { localStorage.setItem(optKey, metricsAllowed ? 'no' : 'yes'); } catch { /* Session only. */ }
    if (metricsAllowed) metric();
  };
  label.append(box, el('span',title));
  const p = el('p',desc + ' ');
  p.append(privacyLink);
  $('privacy').replaceChildren(label,p);
}
function followEvent(e) {
  if (e.type === 'auxclick' && e.button !== 1) return;
  const a = e.target.closest('a');
  if (!a) return;
  const eventName = a.dataset.event;
  if (eventName === 'download_drive') {
    metric('download_installer', 'Google Drive');
  } else if (eventName === 'download_installer' || eventName === 'download_gitee') {
    metric('download_installer', eventName === 'download_gitee' ? 'Gitee' : 'GitHub');
  } else if (eventName) metric(eventName);
  else if (a.id === 'guide' || a.id === 'read-guide') metric('open_player_guide');
  else if (a.pathname.endsWith('/issues')) metric('report_issue', a.hostname);
  else if (a.pathname.endsWith('/recvx-native')) metric('open_source', a.hostname);
}
document.addEventListener('click', followEvent);
document.addEventListener('auxclick', followEvent);
$('input').addEventListener('change', e => { if(e.target.files.length) metric('verify_installer'); }, true);

// The release is pinned to the installer whose SHA-256 is shown here.
let downloads, starTotal;
function drawStats() {
  $('dlStat').hidden = downloads === undefined;
  if (downloads !== undefined) $('dlCount').textContent = downloads.toLocaleString(language);
  $('stars').textContent = starTotal === undefined ? '' : '★ ' + starTotal.toLocaleString(language);
}
async function loadStat(kind) {
  const key = 'recvx.169.' + kind;
  let cached;
  try { cached = JSON.parse(localStorage.getItem(key)); } catch { /* Missing cache. */ }
  const show = n => {
    if (kind === 'downloads') downloads = n;
    else starTotal = n;
    drawStats();
  };
  if (cached && Number.isSafeInteger(cached.n) && cached.n >= 0 && Date.now()-cached.time < 86400000) {
    show(cached.n);
    if (Date.now()-cached.time < 1800000) return;
  }
  const abort = new AbortController(), timeout = setTimeout(()=>abort.abort(),6000);
  try {
    const suffix = kind === 'downloads' ? '/releases/tags/v1.0.69' : '';
    const response = await fetch('https://api.github.com/repos/alexpad308/recvx-native' + suffix,
      {signal:abort.signal, credentials:'omit', referrerPolicy:'no-referrer'});
    if (!response.ok) return;
    const data = await response.json();
    const asset = data.assets?.find(x=>x.name === 'recvx-native-public-169-setup.exe' && x.size === 187155500);
    const n = suffix ? asset?.download_count : data.stargazers_count;
    if (!Number.isSafeInteger(n) || n < 0) return;
    show(n);
    localStorage.setItem(key,JSON.stringify({n,time:Date.now()}));
  } catch { /* A missing API response leaves only verified data on screen. */ }
  finally { clearTimeout(timeout); }
}

const introductions = {
  zh: {site:'Bilibili', link:'https://www.bilibili.com/video/BV1AESJziEuV/',
    embed:'https://player.bilibili.com/player.html?bvid=BV1AESJziEuV&page=1&autoplay=0&danmaku=0&high_quality=1'},
  en: {site:'YouTube', link:'https://www.youtube.com/watch?v=9jsOD5zvxcE',
    embed:'https://www.youtube-nocookie.com/embed/9jsOD5zvxcE'}
};
const lightbox = $('lightbox');
let filter='all', slide=0, compareId=0, viewMode='photos', sequence=[], video=false;
function loadImage(src, alt) {
  const img = el('img');
  img.alt = alt;
  img.decoding = 'async';
  img.loading = 'lazy';
  img.src = src;
  return img;
}
function shotName(shot) {
  return ui()[shot.type] + ' · ' + String(stills.indexOf(shot)+1).padStart(2,'0');
}
function displaySlide(i) {
  video = false;
  slide = (i + sequence.length) % sequence.length;
  const shot = sequence[slide];
  const photo = loadImage(shot.src, shotName(shot));
  photo.loading='eager';
  $('stage').className='';
  lightbox.scrollTop = lightbox.scrollLeft = 0;
  $('stage').replaceChildren(photo);
  $('caption').textContent = ui()[shot.type] + ' · ' + (slide+1) + ' / ' + sequence.length;
  $('prev').hidden = $('next').hidden = sequence.length < 2;
}
function play(clip) {
  if (!lightbox.showModal) return window.open(clip.link,'_blank','noopener');
  video = true;
  const frame = el('iframe');
  frame.title = clip.site + ' · ' + ui().watch;
  frame.allow = 'fullscreen; picture-in-picture';
  frame.allowFullscreen = true;
  frame.referrerPolicy='strict-origin-when-cross-origin';
  frame.src = clip.embed;
  $('stage').className='';
  $('stage').replaceChildren(frame);
  const direct = el('a', clip.site + ' ↗');
  direct.href = clip.link;
  direct.target = '_blank';
  direct.rel = 'noreferrer noopener';
  $('caption').replaceChildren(direct);
  $('prev').hidden = $('next').hidden = true;
  lightbox.showModal();
  $('close').focus();
  metric('video_open',clip.site);
}
$('prev').onclick = () => displaySlide(slide-1);
$('next').onclick = () => displaySlide(slide+1);
$('close').onclick = () => lightbox.close();
lightbox.onclose = () => { $('stage').replaceChildren(); video=false; };
lightbox.onclick = e => { if(e.target === lightbox) lightbox.close(); };
lightbox.onkeydown = e => {
  if (!video && ['ArrowLeft','ArrowRight'].includes(e.key)) {
    e.preventDefault();
    displaySlide(slide+(e.key === 'ArrowLeft' ? -1 : 1));
  }
};
let startPos;
$('stage').ontouchstart = e => { startPos = e.touches.length === 1 ? e.touches[0] : null; };
$('stage').ontouchend = e => {
  if (!startPos || video || $('stage').className) return;
  const touch = e.changedTouches[0];
  const dx = touch.clientX-startPos.clientX;
  if (Math.abs(dx)>50 && Math.abs(touch.clientY-startPos.clientY)<Math.abs(dx)) displaySlide(slide+(dx<0?1:-1));
  startPos=null;
};
$('stage').onclick = e => { if(e.target.tagName === 'IMG') $('stage').classList.toggle('zoom'); };
function renderPhotos() {
  const grid = tagged('div','gridPhotos');
  const fill = value => {
    filter=value;
    sequence = stills.filter(s => filter==='all'||s.type===filter);
    grid.replaceChildren(...sequence.map((shot,i) => {
      const b = press('', () => {
        if (!lightbox.showModal) return window.open(shot.src,'_blank','noopener');
        displaySlide(i);
        lightbox.showModal();
        $('close').focus();
      });
      b.append(loadImage(shot.src,''), el('span', shotName(shot)));
      return b;
    }));
  };
  const types = ['all',...new Set(stills.map(s=>s.type))];
  $('viewer').replaceChildren(switches(types.map(t=>[t,ui()[t]]),filter,fill),grid);
  fill(filter);
}
function renderCompare() {
  const area = tagged('div','compare');
  area.dir='ltr';
  const film = pairs[compareId];
  const handle = el('input');
  handle.type='range';
  handle.min='0';
  handle.max='100';
  handle.value='50';
  handle.setAttribute('aria-label',ui().compare + ' · PS2 / HD');
  handle.oninput=()=>area.style.setProperty('--at',handle.value+'%');
  handle.onchange=()=>metric('view_comparison');
  area.append(loadImage(film.hd,'HD'), Object.assign(loadImage(film.sd,'PS2'),{className:'before'}),
    el('em',ui().original+' · PS2'),el('em','HD · 1920×1056'),tagged('span','seam'),handle);
  const strip = tagged('div','strip');
  pairs.forEach((p,i) => {
    const b = press('',()=>{compareId=i;renderCompare();$('viewer').querySelectorAll('button')[i].focus({preventScroll:true});},i===compareId);
    b.append(loadImage(p.hd,''),el('span','CG / 0'+(i+1)));
    strip.append(b);
  });
  $('viewer').replaceChildren(area);
  if(pairs.length>1) $('viewer').append(strip);
}
function renderMedia() {
  const names = ['photos'];
  if(pairs.length) names.push('compare');
  $('mediaTabs').replaceChildren(switches(names.map(id=>[id,ui()[id]]),viewMode,id=>{
    viewMode=id;
    if(id==='compare') metric('view_comparison');
    id==='compare'?renderCompare():renderPhotos();
  }));
  viewMode==='compare'?renderCompare():renderPhotos();
  const clip = language.startsWith('zh-') ? introductions.zh : introductions.en;
  const trailer = $('trailer');
  trailer.href = clip.link;
  trailer.querySelector('small').textContent = clip.site.toUpperCase() + ' ↗';
  const direct = document.querySelector('.filmline a');
  direct.href = clip.link;
  direct.textContent = clip.site + ' ↗';
  $('clips').replaceChildren(press('▶  '+ui().watch,()=>play(clip)));
  trailer.onclick = e => {
    if(e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return;
    e.preventDefault();
    play(clip);
  };
  for (const key of ['close','prev','next']) $(''+key).setAttribute('aria-label',ui()[key]);
}
// Published classic_pad / modern_pad rows in the same order as the player guide.
const padRows = [
  [[6],[1,2],[12],[2,1],[3],[],[4],[],[5],[],[10],[4],[9],[9,10],[2,1,10]],
  [[7],[8],[1],[2],[11],[11],[4],[6],[5],[12],[4],[9],[10],[10],[2,10]]
];
const padNames = {
  Xbox:['X','A','B','Y','LB','RB','LT','RT','View','Menu','LS','RS'],
  PS4:['□','×','○','△','L1','R1','L2','R2','SHARE','OPTIONS','L3','R3'],
  PS5:['□','×','○','△','L1','R1','L2','R2','Create','Options','L3','R3']
};
let padDevice = 'keys', profile = 1, selectedAction = 0;
let jp = /^(zh|ja)/.test(systemLocale());
function padGraphic(names) {
  // The project's settings artwork uses a 320 x 220 coordinate system.
  const xbox = padDevice === 'Xbox';
  const svg = document.createElementNS('http://www.w3.org/2000/svg','svg');
  const draw = (parent,tag,attrs) => {
    const s = document.createElementNS(svg.namespaceURI,tag);
    for (const [key,value] of Object.entries(attrs)) s.setAttribute(key,value);
    parent.append(s);
    return s;
  };
  svg.setAttribute('viewBox','-90 -14 500 238');
  svg.setAttribute('class','pad');
  svg.setAttribute('dir','ltr');
  svg.setAttribute('role','group');
  svg.setAttribute('aria-label',padDevice);
  const image = draw(svg,'image',{href:'pad-'+padDevice.toLowerCase()+'.webp',width:320,height:220});
  image.addEventListener('error',()=>{ svg.hidden=true; svg.style.display='none'; });
  const label = (g,x,y,text,cls) => {
    draw(g,'text',{x,y,class:cls,'dominant-baseline':'central','aria-hidden':true}).textContent=text;
  };
  function key(i) {
    const g=draw(svg,'g',{'data-key':i,class:'padKey'});
    draw(g,'title',{}).textContent=names[i-1];
    return g;
  }
  function mark(g,x,y,w,h,r,hitW=w,hitH=h) {
    const area=(a,b)=>({x:x-a/2,y:y-b/2,width:a,height:b,rx:r});
    draw(g,'rect',{...area(hitW,hitH),class:'padHit'});
    draw(g,'rect',{...area(w,h),class:'padBorder'});
    draw(g,'rect',{...area(w,h),class:'padRing'});
  }
  [[239,76],[260,97],[281,76],[260,55]].forEach(([x,y],i)=>{
    mark(key(i+1),x,y+0.5,24,24,12,29,29);
  });
  for (const side of [0,1]) {
    const px = x=>side?320-x:x;
    const stick=key(11+side);
    const [sx,sy]=xbox && !side?[65,76]:[px(111),118];
    mark(stick,sx,sy-1,43,43,22,54,54);
    label(stick,sx,sy-1,names[10+side],'stickName');
    const calls=[
      [7,3,'M-16 3 H34 Q40 3 45 5 L61 13',77,14,34,12,5],
      [5,41,'M-16 41 H17 Q24 41 29 37 L45 26 Q48 24 54 24',77,24,45,7,3],
      xbox ? [9,79,'M-16 79 H2 Q10 79 14 73 L36 46 Q43 37 54 37 H92 Q100 37 106 44 L123 69',130,77,21,21,11]
           : [9,79,'M-16 79 H3 Q10 79 16 73 L40 46 Q45 40 54 40 H73 Q80 40 84 45',90,46,13,21,6]
    ];
    for(const [n,row,route,x,y,w,h,r] of calls) {
      const id=n+side, g=key(id);
      const line=draw(g,'g',side?{transform:'translate(320 0) scale(-1 1)'}:{});
      draw(line,'path',{d:route,class:'wireShadow'});
      draw(line,'path',{d:route,class:'wire'});
      mark(g,px(x),y,w,h,r,n===9?26:w,n===9?27:h);
      const cx=px(-52);
      draw(g,'rect',{x:cx-36,y:row-14,width:72,height:28,rx:5,class:'tagBox'});
      label(g,cx,row,names[id-1],n===9?'menuName':'triggerName');
    }
  }
  return svg;
}
function renderControls(guide) {
  const [titles,...bindings] = guide.bindings;
  const devices = [['keys',ui().keyboard],['Xbox','Xbox'],['PS4','PS4'],['PS5','PS5']];
  $('keyHead').textContent = $('keyLink').textContent = guide.sections[1].title;
  const toolbar=tagged('div','keyFilters'), body=$('keyBody');
  const choice = el('select');
  choice.setAttribute('aria-label',titles[0]);
  for(const title of titles.slice(1)) choice.append(new Option(title));
  choice.selectedIndex = profile;
  const query=el('input');
  query.type='search';
  query.placeholder=ui().keys;
  query.setAttribute('aria-label',ui().keys);
  query.maxLength=60;
  toolbar.append(choice,query);
  const buttons = switches(devices,padDevice,d=>{padDevice=d;paint();});
  const keys = tagged('div','keys'), illustration=el('div'), none=el('p',ui().empty);
  const region=el('select');
  region.setAttribute('aria-label','controller.region');
  region.dir='ltr';
  region.onchange=()=>{jp=region.selectedIndex===1;paint();};
  choice.onchange=()=>{profile=choice.selectedIndex;selectedAction=0;paint();};
  query.oninput=paint;
  body.replaceChildren(buttons,toolbar,illustration,keys,none,el('p',guide.keyHelp));
  function paint() {
    const names=padNames[padDevice];
    const pad = names ? padGraphic(names) : null;
    illustration.replaceChildren();
    illustration.className = pad ? 'padFigure' : '';
    const status = tagged('div','padStatus');
    status.setAttribute('role','status');
    status.setAttribute('aria-atomic','true');
    if(pad) {
      region.replaceChildren(new Option('US · '+names[1]+' ✓'),new Option('JP · '+names[2]+' ✓'));
      region.selectedIndex=jp?1:0;
      toolbar.append(region);
      illustration.append(pad,status);
    } else region.remove();
    keys.replaceChildren();
    const areas=padRows[profile].map(lst=>lst.map(k=>jp && [2,3].includes(k)?5-k:k));
    const select = i=>{
      selectedAction=i;
      for(const b of keys.children) b.setAttribute('aria-pressed',String(Number(b.dataset.irow)===i));
      if (!pad) return;
      for (const g of pad.querySelectorAll('g[data-key]')) {
        const active=areas[i].includes(+g.dataset.key);
        g.classList.toggle('hot',active);
        if (g.hasAttribute('role')) g.setAttribute('aria-pressed',String(active));
      }
      const cap = el('kbd',areas[i].map(k=>names[k-1]).join(' / '));
      cap.dir='ltr';
      status.replaceChildren(cap,el('span',bindings[i][0]));
    };
    bindings.forEach(([name,...values],i)=>{
      const codes=pad?areas[i].map(k=>names[k-1]).join(' / '):values[profile];
      if(!codes||codes==='—'||!includesTerm(name+' '+codes,query.value)) return;
      const b = press('',()=>select(i));
      b.dataset.irow=i;
      b.onpointerenter=()=>select(i);
      b.onfocus=()=>select(i);
      const code=el('kbd',codes);
      code.dir='ltr';
      b.append(el('span',name),code);
      keys.append(b);
    });
    none.hidden = keys.children.length>0;
    status.hidden = !none.hidden;
    if(none.hidden) select([...keys.children].some(b=>+b.dataset.irow===selectedAction)?selectedAction:+keys.firstChild.dataset.irow);
    pad?.querySelectorAll('g[data-key]').forEach(g=>{
      const matches = [...keys.children].filter(b=>areas[+b.dataset.irow].includes(+g.dataset.key));
      if(!matches.length) return;
      g.setAttribute('role','button');
      g.setAttribute('aria-pressed',String(g.classList.contains('hot')));
      g.setAttribute('tabindex','0');
      const hint = names[+g.dataset.key-1]+' · '+matches.map(b=>b.firstChild.textContent).join(' / ');
      g.setAttribute('aria-label',hint);
      g.querySelector('title').textContent=hint;
      g.onclick=()=>select(+matches[(matches.findIndex(b=>+b.dataset.irow===selectedAction)+1)%matches.length].dataset.irow);
      g.onkeydown=e=>{ if(e.key==='Enter'||e.key===' '){ e.preventDefault();g.onclick(); } };
    });
  }
  paint();
}
function includesTerm(s,term) {
  const norm = v=>v.normalize('NFKC').toLocaleLowerCase(language).trim();
  return norm(s).includes(norm(term));
}
function filterFAQ() {
  let total=0;
  for (const row of $('questions').children) {
    row.hidden=!includesTerm(row.textContent,$('search').value);
    if(!row.hidden) total++;
  }
  $('empty').hidden=total>0;
}
function menu(open) {
  $('nav').classList.toggle('show',open);
  $('menu').setAttribute('aria-expanded',String(open));
}
$('menu').onclick=()=>menu(!$('nav').classList.contains('show'));
document.addEventListener('click',e=>{if(!e.target.closest('#menu'))menu(false);});
document.addEventListener('keydown',e=>{if(e.key==='Escape')menu(false);});
$('search').oninput=filterFAQ;
function renderExtra() {
  renderSpotlight(language);
  const copy=ui();
  document.querySelectorAll('[data-t]').forEach(e=>e.textContent=copy[e.dataset.t]);
  $('search').placeholder=copy.search;
  $('search').setAttribute('aria-label',copy.search);
  $('menu').setAttribute('aria-label',copy.menu);
  $('empty').textContent=copy.empty;
  $('release').querySelector('time').textContent=new Intl.DateTimeFormat(language,{dateStyle:'long',timeZone:'UTC'}).format(new Date($('release').querySelector('time').dateTime));
  const guide=typeof playerGuides==='undefined'?null:playerGuides[language];
  if(guide) {
    const speed=$('field-guide').querySelectorAll('details')[4];
    speed.id='speed';
    $('speedLink').textContent=guide.sections[4].title;
    $('speedLink').onclick=()=>{speed.open=true;};
    $('keyLink').onclick=()=>{$('controls').open=true;};
    const shortcut = el('a', guide.sections[4].title+' ↗');
    shortcut.href = '#speed';
    shortcut.onclick = () => { speed.open = true; };
    const fileHelp = el('a', copy.downloads+' · SHA-256 ↗');
    fileHelp.href = '#assist-check';
    fileHelp.onclick = () => { if ($('assist-check')) $('assist-check').open = true; };
    $('practice').replaceChildren(shortcut, fileHelp);
    const more = [...copy.faq,guide.sections[1].items[2],guide.sections[2].items[0],guide.sections[4].items[0]];
    for(const [q,a] of more) {
      const d=el('details');
      d.append(el('summary',q),el('p',a));
      $('questions').append(d);
    }
    renderControls(guide);
  }
  filterFAQ();
  drawStats();
  privacy();
  renderMedia();
  window.mountAssist?.($('assistant'),language);
  window.mountSave?.($('save'),language);
}
function openHash() {
  if(location.hash==='#assist-check' && $('assist-check')) $('assist-check').open=true;
  if(location.hash==='#controls') $('controls').open=true;
  if(location.hash==='#speed' && $('speed')) $('speed').open=true;
  if(location.hash==='#save' && $('save').firstChild) $('save').firstChild.open=true;
}
window.addEventListener('hashchange',openHash);
render();
openHash();
if (typeof archiveUI !== 'undefined') metric();
loadStat('downloads');
loadStat('stars');
