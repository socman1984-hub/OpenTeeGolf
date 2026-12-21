// The course editor's "Earlier versions" panel (the helper's side: lib/history.js). Every save keeps
// the course as it then is; here the player sees each version - when, what it changed, the space it
// takes - compares any two with the differences marked on the map, goes back to one, or deletes them.
//
// Going back changes the saved course, not the one open here: it isn't done over unsaved work, and
// the editor loads the course again after.
// The editor hands in (ed): courseId, toScreen, draw, setStatus, fit, isDirty, reload.

const $ = (id) => document.getElementById(id);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const COLOUR = { added: '#4df26b', changed: '#ffd24a', removed: '#ff5a48' };
const SHOWN = 12, ROWS = 40;   // (versions listed till Show all; differences of one kind listed)
const when = (iso) => { const d = new Date(iso); return Number.isNaN(+d) ? '' : d.toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' }); };
const size = (n) => (n < 1024 ? `${n} bytes` : n < 1048576 ? `${(n / 1024).toFixed(n < 10240 ? 1 : 0)} KB` : `${(n / 1048576).toFixed(1)} MB`);
const plural = (n, one) => `${n} ${one}${n === 1 ? '' : 's'}`;
const WHAT = {
  first: () => 'The course before versions were kept', save: () => 'Saved', assistant: (v) => `Changed by ${v.by || 'your AI assistant'}`, takeback: () => 'AI assistant\'s changes taken back',
  update: () => 'Updated from the map', restore: (v) => `Went back to ${when(v.note)}`, designers: () => 'Changed with the designers', other: () => 'Changed outside a save',
};
const what = (v) => (WHAT[v.kind] || WHAT.save)(v);

export function initHistoryPanel(ed) {
  const api = async (path = '', body) => {
    const r = await fetch(`/api/courses/${ed.courseId}/history${path}`, body ? { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) } : undefined);
    const b = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(b.error || `The helper said ${r.status}`);
    return b;
  };
  let state = null, from = '', to = 'now', found = null, picked = null, all = false, busy = false, under = '';
  const open = new Set();
  const isOpen = () => $('versions').open;

  // (the course kept as it is now first, if no version has it: changed by the game's designers, say)
  async function refresh() {
    try {
      await api('/check', {});
      state = await api();
      const has = (id) => state.versions.some((v) => v.id === id);
      if (!has(from)) from = state.versions[1]?.id || '';
      if (to !== 'now' && !has(to)) to = 'now';
      $('v-say').textContent = '';
    } catch (err) { $('v-say').textContent = err.message; }
    render();
  }

  function render() {
    if (!state) return;
    const vs = state.versions, older = vs.filter((v) => !v.current).length;
    $('v-size').innerHTML = `This course: <b>${plural(vs.length, 'version')}, ${size(state.bytes)} in all</b><br>All your courses: ${size(state.all.bytes)}, ${plural(state.all.courses, 'course')}`;
    $('v-all').classList.toggle('hidden', !older);
    $('v-compare').classList.toggle('hidden', vs.length < 2);
    const opt = (v, sel) => `<option value="${v.id}"${v.id === sel ? ' selected' : ''}>${esc(when(v.at))} · ${esc(v.current ? 'now' : what(v))}</option>`;
    $('v-from').innerHTML = vs.map((v) => opt(v, from)).join('');
    $('v-to').innerHTML = `<option value="now"${to === 'now' ? ' selected' : ''}>The course now</option>${vs.map((v) => opt(v, to)).join('')}`;
    const results = !found ? '' : `
      <h4>${found.n ? plural(found.n, 'difference') : 'No differences between them.'}</h4>
      ${!found.n ? '' : `<div class="v-key muted small">${[['added', 'Added'], ['changed', 'Changed (dashed: as it was)'], ['removed', 'Taken out']].map(([k, t]) => `<span><span class="dot" style="background:${COLOUR[k]}"></span>${t}</span>`).join('')}</div>`}
      ${found.groups.map((g, i) => `
        <div class="a-head"><button class="a-fold" data-fold="${esc(g.title)}" title="Each of them">${open.has(g.title) ? '▾' : '▸'}</button><div>${esc(g.title)}: ${esc(g.text)}</div></div>
        ${!open.has(g.title) ? '' : `<ul class="ref-list">${g.items.slice(0, ROWS).map((o, k) => `
          <li data-item="${i}:${k}" class="${picked === `${i}:${k}` ? 'picked' : ''}"><span class="dot" style="background:${COLOUR[o.what]}"></span><div>${esc(o.text)}${Number.isFinite(o.x) ? '<div class="btn-row"><button>Show</button></div>' : ''}</div></li>`).join('')}
          ${g.n > ROWS ? `<li class="muted small">… and ${g.n - ROWS} more, marked on the map</li>` : ''}</ul>`}`).join('')}`;
    $('v-found').innerHTML = under ? '' : results;
    const list = all ? vs : vs.slice(0, SHOWN);
    $('v-list').innerHTML = !vs.length ? '<div class="muted small">None yet: the next save keeps the first.</div>' : `${list.map((v) => `
      <div class="a-set" data-version="${v.id}">
        <div class="v-top"><b>${esc(when(v.at))}</b><span class="muted small" title="What deleting it alone frees">${size(v.own)}</span></div>
        <div class="muted small">${esc(what(v))}${v.current ? ' · <b>the course now</b>' : ''}</div>
        ${v.kind === 'assistant' && v.note ? `<div class="muted small">${esc(v.note)}</div>` : ''}
        ${v.did.length ? `<ul class="v-did small">${v.did.slice(0, 3).map((t) => `<li>${esc(t)}</li>`).join('')}${v.did.length > 3 ? `<li class="muted">and ${v.did.length - 3} more</li>` : ''}</ul>` : ''}
        ${v.moved ? '<div class="muted small">The course has been built again round another point on the map since, so this one can\'t be used.</div>' : ''}
        ${v.current ? '' : `<div class="btn-row">${v.moved ? '' : `<button data-do="compare">${found && under === v.id ? 'Hide' : 'Compare with now'}</button><button data-do="back">Go back to this</button>`}<button data-do="delete">Delete…</button></div>`}
        ${found && under === v.id ? `<div class="v-found">${results}</div>` : ''}
      </div>`).join('')}
      ${list.length < vs.length ? `<button id="v-more">Show all ${vs.length}</button>` : ''}
      <div class="muted small">The size beside each is what deleting it alone frees. What it shares with other versions stays while one of them needs it.</div>`;
    if ($('v-more')) $('v-more').onclick = () => { all = true; render(); };
    ed.draw();
  }

  async function run(f) {
    if (busy) return;
    busy = true;
    try { await f(); } catch (err) { ed.setStatus(err.message); $('v-say').textContent = err.message; }
    busy = false;
  }
  const clear = () => { found = null; picked = null; under = ''; open.clear(); };
  // (at: the version whose button it was, what is found shown under it; none: in the Compare box)
  const compare = (at = '') => run(async () => { clear(); under = at; $('v-say').textContent = ''; found = await api(`/compare?a=${from}&b=${to}`); render(); });

  function goBack(v) {
    if (ed.isDirty()) { ed.setStatus('Save your own changes first (they\'re kept as a version too): going back changes the saved course.'); return; }
    if (!confirm(`Go back to the version of ${when(v.at)}?\n\nThe course goes back to how it was then. The course as it is now is kept as a version too, so you can change your mind.`)) return;
    run(async () => { await api('/restore', { id: v.id }); ed.reload(`Back to the version of ${when(v.at)}`); });
  }
  // (deleted for good: asked twice)
  function remove(list) {
    const one = list.length === 1, these = one ? `the version of ${when(list[0].at)}` : `these ${list.length} earlier versions`;
    if (!list.length || !confirm(`Delete ${these}?\n\nYou won't be able to go back to ${one ? 'it' : 'them'} or compare with ${one ? 'it' : 'them'} again. The course itself doesn't change.`)) return;
    if (!confirm(`Are you absolutely sure? Deleting ${these} can't be undone.`)) return;
    run(async () => {
      const r = await api('/delete', { ids: list.map((v) => v.id) });
      clear();
      ed.setStatus(`${plural(r.deleted, 'version')} deleted: ${size(r.freed)} freed`);
      await refresh();
    });
  }

  $('v-from').onchange = (e) => { from = e.target.value; clear(); render(); };
  $('v-to').onchange = (e) => { to = e.target.value; clear(); render(); };
  $('v-go').onclick = () => compare();
  $('v-mark').onchange = () => ed.draw();
  $('v-all').onclick = () => remove(state.versions.filter((v) => !v.current));
  $('v-list').addEventListener('click', (e) => {
    const b = e.target.closest('button[data-do]'), v = b && state.versions.find((x) => x.id === b.closest('[data-version]').dataset.version);
    if (!v) return;
    if (b.dataset.do === 'compare') { if (found && under === v.id) { clear(); render(); } else { from = v.id; to = 'now'; compare(v.id); } }
    if (b.dataset.do === 'back') goBack(v);
    if (b.dataset.do === 'delete') remove([v]);
  });
  $('versions').addEventListener('click', (e) => {
    const f = e.target.closest('[data-fold]'), li = e.target.closest('li[data-item]');
    if (f) { const t = f.dataset.fold; if (!open.delete(t)) open.add(t); render(); return; }
    if (!li) return;
    picked = li.dataset.item;
    const [g, k] = picked.split(':'), o = found.groups[g].items[k], pad = Math.max(40, (o.r || 10) * 2.5);
    if (Number.isFinite(o.x)) ed.fit(o.pts ? [...o.pts, ...(o.was || [])] : [[o.x - pad, o.z - pad], [o.x + pad, o.z + pad]]);
    render();
  });
  $('versions').addEventListener('toggle', () => { if (isOpen()) refresh(); else ed.draw(); });
  api('/check', {}).catch(() => {});

  return {
    // (the course was saved: a new version)
    saved() { clear(); if (isOpen()) refresh(); },
    // The differences marked on the map, while the panel is open: green added, red taken out, yellow
    // changed - dashed as it was, solid as it is
    drawOverlay(ctx, scale) {
      if (!isOpen() || !found || !$('v-mark').checked) return;
      const path = (pts, close) => { ctx.beginPath(); pts.forEach(([x, z], i) => { const p = ed.toScreen(x, z); if (i) ctx.lineTo(...p); else ctx.moveTo(...p); }); if (close) ctx.closePath(); ctx.stroke(); };
      found.groups.forEach((g, i) => g.items.forEach((o, k) => {
        if (!Number.isFinite(o.x)) return;
        ctx.strokeStyle = COLOUR[o.what]; ctx.lineWidth = picked === `${i}:${k}` ? 4 : 2.25;
        if (o.was) { ctx.setLineDash([8, 5]); path(o.was, !o.line); ctx.setLineDash([]); }
        if (o.from) path([o.from, [o.x, o.z]]);
        if (o.pts) path(o.pts, !o.line);
        else { ctx.beginPath(); ctx.arc(...ed.toScreen(o.x, o.z), Math.max(6, (o.r || 4) * scale + 3), 0, 7); ctx.stroke(); }
      }));
    },
  };
}
