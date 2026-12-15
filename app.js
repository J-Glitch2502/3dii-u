// 3Dii U site. Everything that changes is read live: the games and the FAQ from main, the downloads and news from the releases,
// game pictures from shots/games/list.json. data/ keeps copies for when GitHub can't be reached.
const REPO = 'J-Glitch2502/3dii-u';
const RAW = `https://raw.githubusercontent.com/${REPO}/main/builder/`;
const $ = (s) => document.querySelector(s);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const day = (iso) => new Date(iso).toLocaleDateString('en-GB', { day: 'numeric', month: 'long', year: 'numeric' });

async function getJSON(...urls) {
  for (const u of urls) {
    try {
      const r = await fetch(u, { cache: 'no-cache' });
      if (r.ok) return await r.json();
    } catch (e) { /* the next one */ }
  }
  return null;
}

// ---- games: merged the way the Builder's Compatibility page does it (builder/gui.py, build_compat_list)
function compatRows(compat) {
  const wiiu = {};
  for (const [id, g] of Object.entries(compat)) if (!id.startsWith('_') && g && typeof g === 'object') wiiu[id] = g;
  Object.assign(wiiu, compat._wiiu || {});
  const cemu = compat._cemu || {};
  return [...new Set([...Object.keys(wiiu), ...Object.keys(cemu)])].map((id) => {
    const c = wiiu[id] || {}, e = cemu[id];
    let name = c.name || (e && e.name) || (compat[id] && compat[id].name) || id;
    if (c.edition) name += ` (${c.edition})`;
    return { id, name, wiiu: c.status || 'Untested', wiiuNote: c.note || '', cemu: e ? (e.status || 'Plays') : 'Untested', cemuNote: (e && e.note) || '' };
  }).sort((a, b) => a.name.localeCompare(b.name, undefined, { sensitivity: 'base' }) || a.id.localeCompare(b.id));
}
const status = (s) => `<span class="st st-${esc(s.toLowerCase())}">${esc(s)}</span>`;
let ROWS = [], FILTER = 'all';
const playsOnWiiU = (r) => r.wiiu === 'Plays' || r.wiiu === 'Complete';

function renderGames() {
  const q = $('#q').value.trim().toLowerCase();
  const list = ROWS.filter((r) => {
    if (q && !r.name.toLowerCase().includes(q)) return false;
    if (FILTER === 'wiiu') return playsOnWiiU(r);
    if (FILTER === 'cemu') return !playsOnWiiU(r) && r.wiiu !== 'Limited' && r.cemu !== 'Untested';
    if (FILTER === 'limited') return r.wiiu === 'Limited' || r.cemu === 'Limited';
    return true;
  });
  $('#games-list').innerHTML = list.length ? list.map((r) => {
    const notes = [r.wiiuNote && `<p><b>Wii U:</b> ${esc(r.wiiuNote)}</p>`, r.cemuNote && `<p><b>Cemu:</b> ${esc(r.cemuNote)}</p>`].filter(Boolean);
    const long = (r.wiiuNote + r.cemuNote).length > 140 || notes.length > 1;
    return `<tr><td>${esc(r.name)}</td><td data-where="Wii U">${status(r.wiiu)}</td><td data-where="Cemu">${status(r.cemu)}</td>
      <td class="note">${notes.join('')}${long ? '<button class="more" type="button">Read all</button>' : ''}</td></tr>`;
  }).join('') : '<tr><td colspan="4" class="empty">No game matches. Try fewer letters, or another filter.</td></tr>';
}

async function loadGames() {
  const compat = await getJSON(RAW + 'compat.json', 'data/compat.json');
  if (!compat) { $('#stats').innerHTML = `The list didn't load. It's in <a href="https://github.com/${REPO}/blob/main/builder/compat.json">compat.json</a> on GitHub.`; return; }
  ROWS = compatRows(compat);
  const cemu = ROWS.filter((r) => r.cemu === 'Plays' || r.cemu === 'Complete').length;
  $('#stats').textContent = `${ROWS.filter(playsOnWiiU).length} of the ${ROWS.length} games in the list play on a Wii U, and ${cemu} in Cemu.`;
  renderGames();
  renderTiles();
}

// the hero: a menu of tiles, a different handful of the games that play on a Wii U at each visit
const TILE_COLOURS = ['#1aa4d8', '#3fb36b', '#f29b38', '#e8536b', '#8b6fd6', '#26b8b0', '#e3c23a', '#5b8def'];
function renderTiles() {
  const seen = new Set();
  const playable = ROWS.filter((r) => playsOnWiiU(r) && !seen.has(r.name) && seen.add(r.name));
  for (let i = playable.length - 1; i > 0; i--) { const j = Math.floor(Math.random() * (i + 1)); [playable[i], playable[j]] = [playable[j], playable[i]]; }
  const shown = playable.slice(0, 11);
  const hue = (name) => TILE_COLOURS[[...name].reduce((h, c) => (h * 31 + c.charCodeAt(0)) >>> 0, 7) % TILE_COLOURS.length];
  const initials = (name) => name.replace(/^the\s+/i, '').split(/[\s:&+\-]+/).filter((w) => /^[A-Za-z0-9]/.test(w)).slice(0, 2).map((w) => w[0]).join('').toUpperCase();
  $('#hero-tiles').innerHTML = shown.map((r) => `<a class="tile" href="#games" style="--c:${hue(r.name)}" title="${esc(r.name)}">
      <span class="tile-mark" aria-hidden="true">${esc(initials(r.name))}</span><span class="tile-name">${esc(r.name)}</span></a>`).join('')
    + `<a class="tile tile-more" href="#games"><span class="tile-mark" aria-hidden="true">+${playable.length - shown.length}</span><span class="tile-name">more that play on a Wii U</span></a>`;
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
  $('#faq-list').innerHTML = Array.isArray(faq)
    ? faq.filter((e) => e && e.q && e.a).map((e) => `<details><summary>${esc(e.q)}</summary><p>${esc(e.a)}</p></details>`).join('')
    : `<p class="muted">The questions didn't load. They're in the <a href="https://github.com/${REPO}/tree/main/builder">Builder's folder</a> on GitHub.</p>`;
}

// ---- releases: the download button for the visitor's system, the other systems beside it, and the news
function platformOf(name) {
  const n = name.toLowerCase();
  if (!n.startsWith('3dii-u-builder') || /\.(sha256|sig|txt)$/.test(n)) return null;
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
const versionOf = (rel) => (rel.name || rel.tag_name || '').replace(/^3Dii U Builder\s*/i, '') || rel.tag_name;
const mb = (b) => `${Math.round(b / 1048576)} MB`;
// the first paragraph of a release's notes, as plain text
function summary(body) {
  const para = (body || '').split(/\r?\n\s*\r?\n/).map((p) => p.trim()).find((p) => p && !p.startsWith('#') && !p.startsWith('-') && !p.startsWith('*'));
  const text = (para || '').replace(/[*_`]/g, '').replace(/\[([^\]]+)\]\([^)]+\)/g, '$1');
  if (text.length <= 300) return text;
  const cut = text.slice(0, 300), end = cut.lastIndexOf('. ');
  return end > 80 ? cut.slice(0, end + 1) : cut.slice(0, cut.lastIndexOf(' ')) + '…';
}

async function loadReleases() {
  let rels = null;
  try {
    const r = await fetch(`https://api.github.com/repos/${REPO}/releases?per_page=20`, { headers: { Accept: 'application/vnd.github+json' } });
    if (r.ok) rels = await r.json();
  } catch (e) { /* the links keep pointing at the releases page */ }
  if (!Array.isArray(rels)) {
    $('#news-list').innerHTML = `<li class="muted">The releases didn't load. They're all on <a href="https://github.com/${REPO}/releases">GitHub</a>.</li>`;
    return;
  }
  rels = rels.filter((r) => !r.draft && !r.prerelease);
  const found = {};
  for (const rel of rels) for (const a of rel.assets || []) {
    const p = platformOf(a.name);
    if (p && !found[p]) found[p] = { platform: p, url: a.browser_download_url, size: a.size, version: versionOf(rel) };
  }
  const mine = found[visitorPlatform()];
  if (mine) {
    $('#dl-main').href = mine.url;
    $('#dl-main-label').textContent = `Download ${mine.version} for ${mine.platform} (${mb(mine.size)})`;
  }
  const others = ['Windows', 'Linux', 'macOS'].filter((p) => p !== (mine && mine.platform));
  const links = others.map((p) => found[p] ? `<a href="${esc(found[p].url)}">${p}</a>` : `${p} (coming soon)`);
  $('#dl-meta').innerHTML = `Also for ${links.join(' and ')}.`;

  $('#news-list').innerHTML = rels.slice(0, 5).map((rel) => `<li>
      <time datetime="${esc(rel.published_at)}">${esc(day(rel.published_at))}</time>
      <h3><a href="${esc(rel.html_url)}" target="_blank" rel="noopener">${esc(rel.name || rel.tag_name)}</a></h3>
      <p>${esc(summary(rel.body))}</p>
    </li>`).join('') + `<li><a href="https://github.com/${REPO}/releases" target="_blank" rel="noopener">All releases</a></li>`;
}

// ---- pictures of games running, when shots/games/list.json names some: [{"file": "mk7.webp", "caption": "Mario Kart 7 on a Wii U"}]
async function loadGallery() {
  const list = await getJSON('shots/games/list.json');
  if (!Array.isArray(list) || !list.length) return;
  $('#gallery').innerHTML = list.map((g) => `<figure><img src="shots/games/${esc(g.file)}" alt="${esc(g.caption)}" loading="lazy"><figcaption>${esc(g.caption)}</figcaption></figure>`).join('');
  $('#gallery-section').hidden = false;
}

// ---- the Builder's screens
const shotImg = $('#shot-img'), shotMissing = $('.shot-missing');
shotImg.addEventListener('load', () => { shotImg.hidden = false; shotMissing.hidden = true; });
shotImg.addEventListener('error', () => { shotImg.hidden = true; shotMissing.hidden = false; });
const isDark = () => (document.documentElement.dataset.theme || (matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light')) === 'dark';
function showShot(t) {
  const src = `shots/${isDark() && t.dataset.dark ? t.dataset.dark : t.dataset.shot}.webp`;
  if (shotImg.getAttribute('src') !== src) { shotImg.src = src; shotImg.alt = `The 3Dii U Builder: ${t.textContent}`; }
}
document.querySelectorAll('.shot-tab').forEach((t) => t.addEventListener('click', () => {
  document.querySelectorAll('.shot-tab').forEach((o) => { o.classList.toggle('on', o === t); o.setAttribute('aria-selected', String(o === t)); });
  showShot(t);
  $('#shot-cap').textContent = t.dataset.cap;
}));

// ---- light and dark: the system's until the visitor picks one
const media = matchMedia('(prefers-color-scheme: dark)');
function showTheme() {
  $('#theme').setAttribute('aria-pressed', String(isDark()));
  showShot($('.shot-tab.on'));
}
$('#theme').addEventListener('click', () => {
  const next = isDark() ? 'light' : 'dark';
  document.documentElement.dataset.theme = next;
  try { localStorage.setItem('theme', next); } catch (e) { /* this visit only */ }
  showTheme();
});
media.addEventListener('change', showTheme);
showTheme();

loadGames();
loadFaq();
loadReleases();
loadGallery();
