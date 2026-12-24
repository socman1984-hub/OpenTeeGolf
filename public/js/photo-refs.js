// The course editor's "Photos of the real course" panel (the helper's side: lib/photoref.js).
// Photos are found on the web or added by the player, placed on the map (by their GPS data, a
// click, or Claude), and looked at by Claude; what it saw comes back as suggestions drawn on the
// map, each applied or skipped here, and a list of what the game can't build yet, copied as text
// for the developers.
//
// The editor hands in what this needs of it (ed): courseId, toScreen, draw, setStatus, fit,
// apply(suggestion) -> what was done (a string) or null, and place(photoId) to start a click on
// the map (which comes back through placed()).

const $ = (id) => document.getElementById(id);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);

const COLOUR = { tree: '#7CFF6B', tree_area: '#3ddc84', remove_trees: '#ff5a48', tall_grass: '#ffc061', clear_tall_grass: '#e9e4dc', building_type: '#b48fe0' };
const SIZE_M = { small: 8, medium: 13, large: 20 };
const name = (id) => String(id || '').replace(/([a-z])([A-Z])/g, '$1 $2');

// A suggestion in words
export function describe(s) {
  const sp = s.species ? ` ${name(s.species)}` : '';
  const across = s.r ? `${Math.round(s.r * 2)} m across` : '';
  if (s.type === 'tree') return `Add a ${s.size || 'medium'}${sp} tree (about ${SIZE_M[s.size] || 13} m)`;
  if (s.type === 'tree_area') return `Plant ${s.density || 'medium'}${sp} trees${s.hMax ? `, ${s.hMin} to ${s.hMax} m tall` : ''}, ${across}`;
  if (s.type === 'remove_trees') return `Take the trees out, ${across}`;
  if (s.type === 'tall_grass') return `Tall grass, ${across}`;
  if (s.type === 'clear_tall_grass') return `Mown short (no tall grass), ${across}`;
  if (s.type === 'building_type') return `This building is a ${s.building}`;
  return s.type;
}

export function initPhotoRefs(ed) {
  const api = (path = '', opts) => fetch(`/api/courses/${ed.courseId}/refs${path}`, opts).then(async (r) => {
    const b = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(b.error || `The helper said ${r.status}`);
    return b;
  });
  const post = (path, body) => api(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body || {}) });
  let state = { photos: [], suggestions: [], notes: [], wishlist: [], job: { state: 'idle' } };
  let picked = null, timer = null, showDone = false;
  const say = (t) => { $('r-job').textContent = t || ''; };

  async function refresh() {
    try { state = await api(); } catch (err) { say(err.message); return; }
    render();
    clearTimeout(timer);
    if (state.job?.state === 'run') timer = setTimeout(refresh, 1500);
  }

  const placeText = (p) => (p.pos
    ? { gps: "Placed by the picture's GPS data", commons: 'Placed by its coordinates on Wikimedia Commons', claude: 'Placed by Claude', you: 'Placed by you' }[p.posFrom] || 'Placed'
    : p.elsewhere ? "Its GPS data says it wasn't taken here" : 'Not placed on the map yet');

  function render() {
    const job = state.job || {}, busy = job.state === 'run';
    say(busy ? `${job.message}…` : job.state === 'idle' ? '' : job.message);
    for (const id of ['r-find', 'r-look']) $(id).disabled = busy;
    const fresh = state.photos.filter((p) => !p.looked).length;
    $('r-look').textContent = !state.photos.length ? 'Ask Claude what they show' : fresh ? `Ask Claude what ${fresh === 1 ? 'the new photo shows' : `the ${fresh} new photos show`}` : 'Claude has looked at every photo';
    $('r-look').disabled = busy || !fresh;

    $('r-photos').innerHTML = state.photos.map((p) => `
      <li data-id="${p.id}" class="${p.id === picked ? 'picked' : ''}">
        <a href="/api/courses/${ed.courseId}/refs/img/${p.file}" target="_blank" rel="noopener"><img loading="lazy" src="/api/courses/${ed.courseId}/refs/img/${p.file}" alt=""></a>
        <div>
          <div>${esc(p.summary || p.caption || (p.source === 'upload' ? 'Your photo' : 'Photo'))}</div>
          <div class="muted small">${p.hole ? `Hole ${p.hole} · ` : ''}${esc(placeText(p))}${p.credit ? ` · ${p.page ? `<a href="${esc(p.page)}" target="_blank" rel="noopener">${esc(p.credit)}</a>` : esc(p.credit)}` : ''}</div>
          <div class="btn-row">
            <button data-do="place" title="Click the map where the picture was taken">${p.pos ? 'Move' : 'Place on map'}</button>
            ${p.pos ? '<button data-do="show">Show</button>' : ''}
            <button data-do="look" ${busy ? 'disabled' : ''}>${p.looked ? 'Look again' : 'Ask Claude'}</button>
            <button data-do="drop" title="Take this photo out">✕</button>
          </div>
        </div>
      </li>`).join('') || '<li class="muted small">No photos yet.</li>';

    const fresh2 = state.suggestions.filter((s) => s.state === 'new');
    const done = state.suggestions.filter((s) => s.state !== 'new');
    const sure = fresh2.filter((s) => s.sure !== 'low');
    const row = (s) => `
      <li data-id="${s.id}" class="${s.id === picked ? 'picked' : ''} ${s.state}">
        <span class="dot" style="background:${COLOUR[s.type] || '#fff'}"></span>
        <div>
          <div>${esc(describe(s))} <span class="sure ${s.sure}">${s.sure === 'high' ? 'sure' : s.sure === 'medium' ? 'fairly sure' : 'a guess'}</span></div>
          ${s.note ? `<div class="muted small">${esc(s.note)}</div>` : ''}
          <div class="btn-row">
            <button data-do="show">Show</button>
            ${s.state === 'new' ? '<button data-do="apply">Apply</button><button data-do="skip">Skip</button>' : `<span class="muted small">${s.state}</span><button data-do="again">Offer again</button>`}
          </div>
        </div>
      </li>`;
    $('r-sugs').innerHTML = !state.suggestions.length ? '' : `
      <h4>What Claude suggests</h4>
      ${sure.length > 1 ? `<div class="btn-row"><button id="r-all">Apply the ${sure.length} it's sure or fairly sure of</button></div>` : ''}
      <ul class="ref-list">${fresh2.map(row).join('') || '<li class="muted small">Nothing left to decide.</li>'}</ul>
      ${done.length ? `<label class="check small"><input id="r-done" type="checkbox" ${showDone ? 'checked' : ''}> Show the ${done.length} applied or skipped</label>${showDone ? `<ul class="ref-list">${done.map(row).join('')}</ul>` : ''}` : ''}`;
    if ($('r-all')) $('r-all').onclick = () => applyMany(sure);
    if ($('r-done')) $('r-done').onchange = (e) => { showDone = e.target.checked; render(); };

    $('r-notes').innerHTML = state.notes.length ? `<h4>About the course as a whole</h4><ul class="ref-notes">${state.notes.map((n) => `<li>${esc(n.text)}</li>`).join('')}</ul>
      <div class="muted small">These aren't placed anywhere: use them with the Trees, Tall grass and Course panels.</div>` : '';

    $('r-wish').innerHTML = state.wishlist.length ? `
      <h4>What the game can't build yet (${state.wishlist.length})</h4>
      <ul class="ref-notes">${state.wishlist.map((w) => `<li><b>${esc(w.what)}</b>${w.where ? ` (${esc(w.where)})` : ''}${w.why ? `: ${esc(w.why)}` : ''}</li>`).join('')}</ul>
      <div class="btn-row"><button id="r-copy">Copy for Discord</button><button id="r-wipe" title="Empty this list">Clear</button></div>
      <div class="muted small">Copy the list and paste it in the Big Splash Golf Discord, so the developers can see what to add.</div>
      <textarea id="r-text" class="hidden" readonly rows="6"></textarea>` : '';
    if ($('r-copy')) $('r-copy').onclick = copyWishlist;
    if ($('r-wipe')) $('r-wipe').onclick = async () => { if (confirm('Empty the list of things the game can\'t build yet?')) { await api('/wishlist', { method: 'DELETE' }); refresh(); } };
    ed.draw();
  }

  // The wish list onto the clipboard, a Discord message at a time (the text shown too, in case the
  // browser won't copy)
  let part = 0;
  async function copyWishlist() {
    const w = await api('/wishlist');
    if (!w.parts.length) return;
    part %= w.parts.length;
    const text = w.parts[part], box = $('r-text');
    box.value = text; box.classList.remove('hidden');
    let copied = false;
    try { await navigator.clipboard.writeText(text); copied = true; } catch { box.focus(); box.select(); }
    const more = w.parts.length > 1 ? ` (part ${part + 1} of ${w.parts.length}: press again for the next)` : '';
    ed.setStatus(copied ? `Copied${more}: paste it in Discord` : `Press Ctrl+C to copy${more}`);
    part++;
  }

  async function mark(list) { try { await post('/mark', { suggestions: list }); } catch (err) { ed.setStatus(err.message); } }
  async function applyMany(list) {
    const marks = [];
    let n = 0;
    for (const s of list) { const did = ed.apply(s, n === 0); if (did) { n++; s.state = 'applied'; marks.push({ id: s.id, state: 'applied' }); } }
    ed.setStatus(n ? `Applied ${n} suggestion${n === 1 ? '' : 's'} (Ctrl+Z undoes them; Save keeps them)` : 'Nothing there to apply');
    await mark(marks);
    render();
  }
  const spot = (o, pad = 60) => ed.fit([[o.x - pad, o.z - pad], [o.x + pad, o.z + pad]]);

  $('r-sugs').addEventListener('click', async (e) => {
    const b = e.target.closest('button[data-do]'), li = e.target.closest('li[data-id]');
    if (!li) return;
    const s = state.suggestions.find((x) => x.id === li.dataset.id);
    if (!s) return;
    picked = s.id;
    if (!b || b.dataset.do === 'show') { spot(s, Math.max(40, (s.r || 10) * 2)); render(); return; }
    if (b.dataset.do === 'apply') {
      const did = ed.apply(s, true);
      ed.setStatus(did ? `${did} (Ctrl+Z undoes it; Save keeps it)` : "Nothing there to change: it's left as a suggestion");
      if (!did) return;
      s.state = 'applied';
    } else s.state = b.dataset.do === 'skip' ? 'skipped' : 'new';
    await mark([{ id: s.id, state: s.state }]);
    render();
  });
  $('r-photos').addEventListener('click', async (e) => {
    const b = e.target.closest('button[data-do]'), li = e.target.closest('li[data-id]');
    if (!b || !li) return;
    const p = state.photos.find((x) => x.id === li.dataset.id);
    if (!p) return;
    picked = p.id;
    try {
      if (b.dataset.do === 'place') ed.place(p.id);
      else if (b.dataset.do === 'show') spot(p.pos, 120);
      else if (b.dataset.do === 'look') { await post('/look', { ids: [p.id] }); refresh(); return; }
      else if (b.dataset.do === 'drop') { await api(`/photo/${p.id}`, { method: 'DELETE' }); refresh(); return; }
    } catch (err) { say(err.message); }
    render();
  });
  $('r-find').onclick = async () => { try { await post('/find'); } catch (err) { say(err.message); } refresh(); };
  $('r-look').onclick = async () => { try { await post('/look'); } catch (err) { say(err.message); } refresh(); };
  $('r-file').onchange = async (e) => {
    const files = [...e.target.files];
    e.target.value = '';
    let n = 0;
    for (const f of files) {
      say(`Adding ${f.name}…`);
      try {
        await api(`/photo?caption=${encodeURIComponent(f.name.replace(/\.\w+$/, '').replace(/[_-]+/g, ' '))}`, { method: 'PUT', headers: { 'Content-Type': f.type || 'image/jpeg' }, body: f });
        n++;
      } catch (err) { say(`${f.name}: ${err.message}`); await new Promise((r) => setTimeout(r, 2500)); }
    }
    await refresh();
    if (n) say(`${n} photo${n === 1 ? '' : 's'} added`);
  };
  // (hidden unless the helper has it turned on: OTG_PHOTO_REFS=1, see server.js)
  api().then((s) => { if (!s.disabled) $('refs').classList.remove('hidden'); }).catch(() => {});
  $('refs').addEventListener('toggle', () => { if ($('refs').open) refresh(); ed.draw(); });

  return {
    // (a click on the map for where a picture was taken)
    async placed(id, x, z) {
      try { await post(`/photo/${id}`, { pos: { x, z } }); ed.setStatus('Photo placed. Ask Claude to look at it again for better placements.'); } catch (err) { ed.setStatus(err.message); }
      refresh();
    },
    // What's drawn on the map while the panel is open: where each photo was taken (and which way
    // it looked), and each suggestion still to be decided
    drawOverlay(ctx, scale) {
      if (!$('refs').open) return;
      for (const s of state.suggestions) {
        if (s.state !== 'new' && s.id !== picked) continue;
        const [sx, sy] = ed.toScreen(s.x, s.z), r = Math.max(6, (s.r || (s.type === 'tree' ? 4 : 8)) * scale);
        ctx.lineWidth = s.id === picked ? 3 : 1.5; ctx.strokeStyle = COLOUR[s.type] || '#fff';
        ctx.setLineDash(s.sure === 'low' ? [3, 4] : [7, 4]);
        ctx.beginPath(); ctx.arc(sx, sy, r, 0, 7); ctx.stroke(); ctx.setLineDash([]);
        ctx.fillStyle = COLOUR[s.type] || '#fff'; ctx.beginPath(); ctx.arc(sx, sy, 2.5, 0, 7); ctx.fill();
      }
      for (const p of state.photos) {
        if (!p.pos) continue;
        const [sx, sy] = ed.toScreen(p.pos.x, p.pos.z);
        if (Number.isFinite(p.heading)) {
          // (the view: a wedge the way the camera faced; north is up the screen)
          const a = ((p.heading - 90) * Math.PI) / 180;
          ctx.fillStyle = 'rgba(255,255,255,0.22)';
          ctx.beginPath(); ctx.moveTo(sx, sy); ctx.arc(sx, sy, 34, a - 0.45, a + 0.45); ctx.closePath(); ctx.fill();
        }
        ctx.fillStyle = p.id === picked ? '#ffd24a' : '#fff'; ctx.strokeStyle = '#111'; ctx.lineWidth = 1.5;
        ctx.beginPath(); ctx.rect(sx - 6, sy - 4.5, 12, 9); ctx.fill(); ctx.stroke();
        ctx.fillStyle = '#111'; ctx.beginPath(); ctx.arc(sx, sy, 2.6, 0, 7); ctx.fill();
      }
    },
  };
}
