// 3Dii U site: the game list and FAQ come live from the repository's main branch, the downloads from its latest release.
// data/ holds copies, used when GitHub can't be reached (a local preview, or a rate limit).
const REPO = 'J-Glitch2502/3dii-u';
const RAW = `https://raw.githubusercontent.com/${REPO}/main/builder/`;
const RELEASES = `https://github.com/${REPO}/releases/latest`;

const $ = (s, el = document) => el.querySelector(s);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

async function getJSON(url, fallback) {
  for (const u of [url, fallback]) {
    if (!u) continue;
    try {
      const r = await fetch(u, { cache: 'no-cache' });
      if (r.ok) return await r.json();
    } catch (e) { /* next */ }
  }
  return null;
}

// ---- games: the same merge the Builder's Compatibility page does (builder/gui.py, build_compat_list)
function compatRows(compat) {
  const wiiu = {};
  for (const [id, g] of Object.entries(compat)) if (!id.startsWith('_') && g && typeof g === 'object') wiiu[id] = g;
  Object.assign(wiiu, compat._wiiu || {});
  const cemu = compat._cemu || {};
  const ids = new Set([...Object.keys(wiiu), ...Object.keys(cemu)]);
  const rows = [];
  for (const id of ids) {
    const c = wiiu[id] || {}, e = cemu[id];
    let name = c.name || (e && e.name) || (compat[id] && compat[id].name) || id;
    if (c.edition) name += ` (${c.edition})`;
    rows.push({
      id, name,
      wiiu: c.status || 'Untested', wiiuNote: c.note || '',
      cemu: e ? (e.status || 'Plays') : 'Untested', cemuNote: (e && e.note) || '',
    });
  }
  return rows.sort((a, b) => a.name.localeCompare(b.name, undefined, { sensitivity: 'base' }) || a.id.localeCompare(b.id));
}

const badge = (s) => `<span class="st st-${esc(s.toLowerCase())}">${esc(s)}</span>`;
let ROWS = [], FILTER = 'all';

function renderGames() {
  const q = $('#q').value.trim().toLowerCase();
  const list = ROWS.filter((r) => {
    if (q && !r.name.toLowerCase().includes(q)) return false;
    const onWiiu = r.wiiu === 'Plays' || r.wiiu === 'Complete';
    if (FILTER === 'wiiu') return onWiiu;
    if (FILTER === 'cemu') return !onWiiu && r.wiiu !== 'Limited' && r.cemu !== 'Untested';
    if (FILTER === 'limited') return r.wiiu === 'Limited' || r.cemu === 'Limited';
    return true;
  });
  const box = $('#games-list');
  if (!list.length) { box.innerHTML = '<tr><td colspan="4" class="empty">No game matches. Try fewer letters, or another filter.</td></tr>'; return; }
  box.innerHTML = list.map((r) => {
    const notes = [r.wiiuNote && `<p><b>Wii U:</b> ${esc(r.wiiuNote)}</p>`, r.cemuNote && `<p><b>Cemu:</b> ${esc(r.cemuNote)}</p>`].filter(Boolean);
    const long = (r.wiiuNote + r.cemuNote).length > 140 || notes.length > 1;
    return `<tr><td>${esc(r.name)}</td><td data-where="Wii U">${badge(r.wiiu)}</td><td data-where="Cemu">${badge(r.cemu)}</td>
      <td class="note">${notes.join('')}${long ? '<button class="more" type="button">Read all</button>' : ''}</td></tr>`;
  }).join('');
}

function renderStats() {
  const plays = ROWS.filter((r) => r.wiiu === 'Plays' || r.wiiu === 'Complete').length;
  const limited = ROWS.filter((r) => r.wiiu === 'Limited').length;
  const cemu = ROWS.filter((r) => r.cemu === 'Plays' || r.cemu === 'Complete').length;
  const rest = ROWS.length - plays - limited;
  $('#stats').innerHTML = `<b>${plays}</b> of ${ROWS.length} listed games play on a Wii U, and ${cemu} in Cemu.`;
  const pct = (n) => (ROWS.length ? (100 * n / ROWS.length).toFixed(2) : 0) + '%';
  $('#meter').innerHTML = `<span class="m-plays" style="width:${pct(plays)}"></span><span class="m-limited" style="width:${pct(limited)}"></span><span class="m-untested" style="width:${pct(rest)}"></span>`;
}

async function loadGames() {
  const compat = await getJSON(RAW + 'compat.json', 'data/compat.json');
  if (!compat) { $('#games-list').innerHTML = `<tr><td colspan="4" class="empty">The list didn't load. It's also in <a href="https://github.com/${REPO}/blob/main/builder/compat.json">compat.json</a> on GitHub.</td></tr>`; return; }
  ROWS = compatRows(compat);
  renderStats();
  renderGames();
}

$('#q').addEventListener('input', renderGames);
document.querySelectorAll('.chip').forEach((b) => b.addEventListener('click', () => {
  document.querySelectorAll('.chip').forEach((c) => { c.classList.toggle('on', c === b); c.setAttribute('aria-pressed', String(c === b)); });
  FILTER = b.dataset.f;
  renderGames();
}));
$('#games-list').addEventListener('click', (e) => {
  const btn = e.target.closest('.more');
  if (!btn) return;
  const row = btn.closest('tr');
  row.classList.toggle('open');
  btn.textContent = row.classList.contains('open') ? 'Show less' : 'Read all';
});

// ---- FAQ
async function loadFaq() {
  const faq = await getJSON(RAW + 'faq.json', 'data/faq.json');
  const box = $('#faq-list');
  if (!Array.isArray(faq)) { box.innerHTML = `<p class="quiet">The questions didn't load. It's in the <a href="https://github.com/${REPO}/tree/main/builder">Builder's folder</a> on GitHub.</p>`; return; }
  box.innerHTML = faq.filter((e) => e && e.q && e.a)
    .map((e) => `<details><summary>${esc(e.q)}</summary><p>${esc(e.a)}</p></details>`).join('');
}

// ---- downloads: a button for each system, from the newest release that has a Builder for it (a release may carry only some),
// the visitor's own system first
function platformOf(name) {
  const n = name.toLowerCase();
  if (!n.startsWith('3dii-u-builder') || n.endsWith('.sha256') || n.endsWith('.sig') || n.endsWith('.txt')) return null;
  if (/mac|darwin|osx|\.dmg$/.test(n)) return 'macOS';
  if (/linux|\.tar\.gz$|\.appimage$/.test(n)) return 'Linux';
  if (/win|\.exe$|\.zip$/.test(n)) return 'Windows';
  return null;
}
function visitorPlatform() {
  const p = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || navigator.userAgent;
  if (/mac/i.test(p)) return 'macOS';
  if (/linux|x11/i.test(p) && !/android/i.test(navigator.userAgent)) return 'Linux';
  if (/win/i.test(p)) return 'Windows';
  return null;
}
const mb = (b) => `${Math.round(b / 1048576)} MB`;

const PLATFORMS = ['Windows', 'Linux', 'macOS'];
const versionOf = (rel) => (rel.name || rel.tag_name || '').replace(/^3Dii U Builder\s*/i, '') || rel.tag_name;

function renderDownloads(found, latest) {
  const mine = found[visitorPlatform()];
  if (mine) {
    $('#dl-main').href = mine.url;
    $('#dl-main-label').textContent = `Download for ${mine.platform}`;
  }
  // on the GamePad's screen, every system's own download
  const button = (p, f) => f
    ? `<a class="touch${f === mine ? ' mine' : ''}" href="${esc(f.url)}">${p} <small>${mb(f.size)}</small></a>`
    : `<span class="touch off" aria-disabled="true">${p} <small>soon</small></span>`;
  $('#dl-meta').innerHTML = PLATFORMS.map((p) => button(p, found[p])).join('');
  $('#dl-list').innerHTML = PLATFORMS.map((p) => {
    const f = found[p];
    if (!f) return `<span class="touch off" aria-disabled="true">${p} <small>coming soon</small></span>`;
    const older = latest && f.version !== versionOf(latest) ? `, ${esc(f.version)}` : '';
    return `<a class="touch${f === mine ? ' mine' : ''}" href="${esc(f.url)}">${p} <small>${mb(f.size)}${older}</small></a>`;
  }).join('') + `<a class="touch" href="https://github.com/${REPO}/releases" target="_blank" rel="noopener">All releases</a>`;
}

async function loadRelease() {
  let rels = null;
  try {
    const r = await fetch(`https://api.github.com/repos/${REPO}/releases?per_page=20`, { headers: { Accept: 'application/vnd.github+json' } });
    if (r.ok) rels = await r.json();
  } catch (e) { /* the buttons below still lead to the releases page */ }
  if (!Array.isArray(rels)) { renderDownloads({}, null); return; }
  rels = rels.filter((r) => !r.draft && !r.prerelease);
  const latest = rels[0] || null;
  const found = {};
  for (const rel of rels) {  // newest first: each system takes the newest Builder made for it
    for (const a of rel.assets || []) {
      const p = platformOf(a.name);
      if (p && !found[p]) found[p] = { platform: p, url: a.browser_download_url, size: a.size, version: versionOf(rel) };
    }
  }
  if (latest) {
    const date = latest.published_at ? new Date(latest.published_at).toLocaleDateString('en-GB', { year: 'numeric', month: 'long', day: 'numeric' }) : '';
    $('#rel-line').innerHTML = `Version ${esc(versionOf(latest))}${date ? `, out since ${esc(date)}` : ''}. <a href="${esc(latest.html_url)}" target="_blank" rel="noopener">See what's new</a>`;
  }
  renderDownloads(found, latest);
}

// ---- the Builder's screens: a tab each; a screen whose picture isn't there yet shows a placeholder
const shotImg = $('#shot-img'), shotView = $('.shot-view'), shotMissing = $('.shot-missing');
shotImg.addEventListener('load', () => { shotView.classList.remove('loading'); shotImg.hidden = false; shotMissing.hidden = true; });
shotImg.addEventListener('error', () => { shotView.classList.remove('loading'); shotImg.hidden = true; shotMissing.hidden = false; });
const isDark = () => (document.documentElement.dataset.theme || (matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light')) === 'dark';
function showShot(t) {  // a screen with a dark picture shows it in the dark theme
  const name = isDark() && t.dataset.dark ? t.dataset.dark : t.dataset.shot;
  const src = `shots/${name}.webp`;
  if (shotImg.getAttribute('src') === src) return;
  shotView.classList.add('loading');
  shotImg.alt = `The 3Dii U Builder: ${t.textContent}`;
  shotImg.src = src;
}
const shotTab = () => $('.shot-tab.on');
document.querySelectorAll('.shot-tab').forEach((t) => t.addEventListener('click', () => {
  document.querySelectorAll('.shot-tab').forEach((o) => { o.classList.toggle('on', o === t); o.setAttribute('aria-selected', String(o === t)); });
  showShot(t);
  $('#shot-cap').textContent = t.dataset.cap;
}));
showShot(shotTab());

// ---- what you need: ticks kept on this device, so a visitor can come back to their list
const NEED_KEY = 'need';
let needDone = {};
try { needDone = JSON.parse(localStorage.getItem(NEED_KEY) || '{}') || {}; } catch (e) { needDone = {}; }
const needBoxes = [...document.querySelectorAll('[data-need]')];
function showNeed() {
  const n = needBoxes.filter((b) => b.checked).length;
  $('#need-count').innerHTML = n === needBoxes.length ? '<b>All set.</b> You have everything.' : `<b>${n}</b> of ${needBoxes.length} ready`;
}
needBoxes.forEach((b) => {
  b.checked = !!needDone[b.dataset.need];
  b.addEventListener('change', () => {
    needDone[b.dataset.need] = b.checked;
    try { localStorage.setItem(NEED_KEY, JSON.stringify(needDone)); } catch (e) { /* kept for this visit */ }
    showNeed();
  });
});
showNeed();

// ---- light and dark: the system's own until the visitor picks one, remembered on this device
const media = matchMedia('(prefers-color-scheme: dark)');
const currentTheme = () => document.documentElement.dataset.theme || (media.matches ? 'dark' : 'light');
function showTheme() {
  const dark = currentTheme() === 'dark';
  $('#theme').setAttribute('aria-pressed', String(dark));
  $('#theme').title = dark ? 'Switch to light' : 'Switch to dark';
  showShot(shotTab());
}
$('#theme').addEventListener('click', () => {
  const next = currentTheme() === 'dark' ? 'light' : 'dark';
  document.documentElement.dataset.theme = next;
  try { localStorage.setItem('theme', next); } catch (e) { /* stays for this visit */ }
  showTheme();
});
media.addEventListener('change', showTheme);
showTheme();

loadGames();
loadFaq();
loadRelease();
