// 3Dii U site. Everything that changes is read live: the games and the FAQ from main, the downloads from the releases, the team
// from the contributors. data/ keeps copies of the games and FAQ for when GitHub can't be reached.
const REPO = 'J-Glitch2502/3dii-u';
const RAW = `https://raw.githubusercontent.com/${REPO}/main/builder/`;
const API = `https://api.github.com/repos/${REPO}`;
const $ = (s) => document.querySelector(s);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

async function getJSON(...urls) {
  for (const u of urls) {
    try {
      const r = await fetch(u, { cache: 'no-cache', headers: u.startsWith(API) ? { Accept: 'application/vnd.github+json' } : {} });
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

// the progress box: how many listed games play on a Wii U, and those that do or nearly do
function renderProgress() {
  const plays = ROWS.filter(playsOnWiiU), limited = ROWS.filter((r) => r.wiiu === 'Limited');
  const pct = ROWS.length ? Math.round(100 * plays.length / ROWS.length) : 0;
  $('#donut').style.setProperty('--p', pct);
  $('#donut-n').textContent = `${pct}%`;
  $('#stats').textContent = `${plays.length} of the ${ROWS.length} games tested so far, ${limited.length} more with known problems.`;
  const seen = new Set();
  $('#progress-list').innerHTML = [...plays, ...limited].filter((r) => !seen.has(r.name) && seen.add(r.name)).map((r) =>
    `<li><span class="mark ${playsOnWiiU(r) ? 'ok' : 'part'}" aria-hidden="true">${playsOnWiiU(r) ? '✓' : '!'}</span>${esc(r.name)}${playsOnWiiU(r) ? '' : ' <small>(limited)</small>'}</li>`).join('');
}

async function loadGames() {
  const compat = await getJSON(RAW + 'compat.json', 'data/compat.json');
  if (!compat) { $('#stats').innerHTML = `The list didn't load. It's in <a href="https://github.com/${REPO}/blob/main/builder/compat.json">compat.json</a>.`; return; }
  ROWS = compatRows(compat);
  renderProgress();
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
  $('#faq-list').innerHTML = Array.isArray(faq)
    ? faq.filter((e) => e && e.q && e.a).map((e) => `<details><summary>${esc(e.q)}</summary><p>${esc(e.a)}</p></details>`).join('')
    : `<p class="muted">The questions didn't load. They're in the <a href="https://github.com/${REPO}/tree/main/builder">Builder's folder</a>.</p>`;
}

// ---- the team: the project's contributors on GitHub, most commits first
async function loadTeam() {
  const people = await getJSON(`${API}/contributors?per_page=30`);
  if (!Array.isArray(people)) { $('#team-list').innerHTML = `<p class="muted center">See the <a href="https://github.com/${REPO}/graphs/contributors">contributors on GitHub</a>.</p>`; return; }
  $('#team-list').innerHTML = people.filter((p) => p.type !== 'Bot' && !/\[bot\]$/.test(p.login)).slice(0, 10).map((p) =>
    `<a class="member" href="${esc(p.html_url)}" target="_blank" rel="noopener"><img src="${esc(p.avatar_url)}&s=168" alt="" width="84" height="84" loading="lazy">
      <div><b>${esc(p.login)}</b><span>${p.contributions} commit${p.contributions === 1 ? '' : 's'}</span></div>
      <svg width="20" height="20" aria-hidden="true"><use href="#i-github"/></svg></a>`).join('');
}

// ---- downloads: each system takes the newest release that has a Builder for it; the visitor's own system first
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
const day = (iso) => new Date(iso).toLocaleDateString('en-GB', { day: 'numeric', month: 'long', year: 'numeric' });

async function loadReleases() {
  let rels = await getJSON(`${API}/releases?per_page=20`);
  if (!Array.isArray(rels)) return;
  rels = rels.filter((r) => !r.draft && !r.prerelease);
  const latest = rels[0];
  const found = {};
  for (const rel of rels) for (const a of rel.assets || []) {
    const p = platformOf(a.name);
    if (p && !found[p]) found[p] = { platform: p, url: a.browser_download_url, size: a.size, version: versionOf(rel) };
  }
  const mine = found[visitorPlatform()];
  if (mine) {
    $('#dl-main').href = mine.url;
    $('#dl-main-label').textContent = `Download for ${mine.platform}`;
  }
  const others = ['Windows', 'Linux', 'macOS'].filter((p) => p !== (mine && mine.platform));
  $('#dl-meta').innerHTML = `${mine ? `Version ${esc(mine.version)}, ${mb(mine.size)}. ` : ''}Also for ${others.map((p) => found[p] ? `<a href="${esc(found[p].url)}">${p}</a>` : `${p} (soon)`).join(' and ')}.`;
  if (latest) $('#rel-line').innerHTML = `Version ${esc(versionOf(latest))}, out since ${esc(day(latest.published_at))}. <a href="${esc(latest.html_url)}" target="_blank" rel="noopener">See what's new</a>.`;
  $('#dl-list').innerHTML = ['Windows', 'Linux', 'macOS'].map((p) => {
    const f = found[p];
    return f ? `<a class="btn${f === mine ? '' : ' ghost'}" href="${esc(f.url)}">${p} <small>${mb(f.size)}</small></a>`
             : `<span class="btn ghost off">${p} <small>soon</small></span>`;
  }).join('');
}

// ---- the Builder's screens
const shotImg = $('#shot-img'), shotMissing = $('.shot-missing');
shotImg.addEventListener('load', () => { shotImg.hidden = false; shotMissing.hidden = true; });
shotImg.addEventListener('error', () => { shotImg.hidden = true; shotMissing.hidden = false; });
const media = matchMedia('(prefers-color-scheme: light)');
const isDark = () => (document.documentElement.dataset.theme || (media.matches ? 'light' : 'dark')) === 'dark';  // dark unless chosen or asked otherwise
function showShot(t) {
  const src = `shots/${isDark() && t.dataset.dark ? t.dataset.dark : t.dataset.shot}.webp`;
  if (shotImg.getAttribute('src') !== src) { shotImg.src = src; shotImg.alt = `The 3Dii U Builder: ${t.textContent}`; }
}
document.querySelectorAll('.shot-tab').forEach((t) => t.addEventListener('click', () => {
  document.querySelectorAll('.shot-tab').forEach((o) => { o.classList.toggle('on', o === t); o.setAttribute('aria-selected', String(o === t)); });
  showShot(t);
  $('#shot-cap').textContent = t.dataset.cap;
}));

// ---- light and dark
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
loadTeam();
