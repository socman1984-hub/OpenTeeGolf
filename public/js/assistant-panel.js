// The course editor's "Your AI assistant" panel (the helper's side: lib/coursemcp.js). The player's
// own assistant (Claude Code, Claude Desktop, Codex...) changes the course through the helper; here
// the player sees what it did, each change marked on the map apart from what was there, takes a
// change set back, and - with "Ask me before each change" - approves or skips each change first.
//
// The assistant changes the saved course, not the one open here, so after a change set is made or
// taken back the editor loads the course again; and it won't do either over unsaved work.
// The editor hands in (ed): courseId, toScreen, draw, setStatus, fit, isDirty, reload.

const $ = (id) => document.getElementById(id);
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);

// (its changes in one colour no tool of the editor's draws in; what it took out in red; what waits dashed)
const MADE = '#ff5fd2', GONE = '#ff5a48', WAITS = '#ffd24a';
const takesOut = (t) => t === 'remove_trees' || t === 'clear_tall_grass';
const when = (iso) => { const d = new Date(iso); return Number.isNaN(+d) ? '' : d.toLocaleString([], { dateStyle: 'medium', timeStyle: 'short' }); };
const cap = (t) => String(t || '').replace(/^./, (c) => c.toUpperCase());

export function initAssistantPanel(ed) {
  const api = (path = '', body) => fetch(`/api/courses/${ed.courseId}/assistant${path}`, body ? { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) } : undefined).then(async (r) => {
    const b = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error(b.error || `The helper said ${r.status}`);
    return b;
  });
  let state = { approve: false, sets: [], pending: [] }, picked = null, open = new Set(), loadedAs = null, timer = null;
  // (what the saved course holds of the assistant's: changed means the editor's copy is out of date)
  const stamp = (s) => s.sets.map((x) => `${x.id}${x.undone ? '-' : '+'}`).join(' ');
  const say = (t) => { $('a-say').textContent = t || ''; };

  async function refresh() {
    try { state = await api(); } catch (err) { say(err.message); return; }
    if (loadedAs === null) loadedAs = stamp(state);
    render();
    clearTimeout(timer);
    if ($('assist').open) timer = setTimeout(refresh, 5000);
  }
  const stale = () => loadedAs !== null && stamp(state) !== loadedAs;

  const row = (o, id, buttons) => `
    <li data-id="${id}" class="${id === picked ? 'picked' : ''}">
      <span class="dot" style="background:${o.wait ? WAITS : takesOut(o.type) ? GONE : MADE}"></span>
      <div>
        <div>${esc(cap(o.text))}</div>
        ${o.why ? `<div class="muted small">${esc(o.why)}</div>` : ''}
        <div class="btn-row">${Number.isFinite(o.x) ? '<button data-do="show">Show</button>' : ''}${buttons}</div>
      </div>
    </li>`;

  function render() {
    $('a-approve').checked = !!state.approve;
    const live = state.sets.filter((s) => !s.undone), n = live.reduce((a, s) => a + (s.changes?.length || 0), 0);
    $('a-stale').classList.toggle('hidden', !stale());

    const p = state.pending;
    $('a-pending').innerHTML = !p.length ? '' : `
      <h4>Waiting for you (${p.length})</h4>
      <div class="btn-row"><button id="a-all" class="primary">Apply all ${p.length}</button><button id="a-none">Skip them all</button></div>
      <ul class="ref-list">${p.map((o) => row({ ...o, wait: true }, o.id, '<button data-do="apply">Apply</button><button data-do="skip">Skip</button>')).join('')}</ul>`;
    if ($('a-all')) $('a-all').onclick = () => decide(p.map((o) => ({ id: o.id, do: 'apply' })));
    if ($('a-none')) $('a-none').onclick = () => decide(p.map((o) => ({ id: o.id, do: 'skip' })));

    $('a-sets').innerHTML = !state.sets.length
      ? '<div class="muted small">Your assistant hasn\'t changed this course yet.</div>'
      : `<h4>What it changed${n ? ` (${n} on the map)` : ''}</h4>${state.sets.map((s, i) => {
        const later = state.sets.slice(0, i).filter((x) => !x.undone).length, list = [...(s.look || []).map((t) => ({ text: `The course's look: ${t}` })), ...(s.changes || [])];
        return `
        <div class="a-set ${s.undone ? 'undone' : ''}" data-set="${s.id}">
          <div class="a-head">
            <button class="a-fold" data-do="fold" title="Its changes">${open.has(s.id) ? '▾' : '▸'}</button>
            <div>
              <div>${esc(s.note || 'No note')}</div>
              <div class="muted small">${s.made} change${s.made === 1 ? '' : 's'} · ${esc(s.by)} · ${esc(when(s.at))}${s.undone ? ' · taken back' : ''}</div>
            </div>
            ${s.undone ? '' : `<button data-do="undo" title="Put the course back as it was before these changes${later ? `, which also takes back the ${later} made after them` : ''}">Take back</button>`}
          </div>
          ${open.has(s.id) ? `<ul class="ref-list">${list.map((ch, k) => row(ch, `${s.id}:${k}`, '')).join('') || '<li class="muted small">Nothing placed on the map.</li>'}</ul>` : ''}
        </div>`;
      }).join('')}`;
    ed.draw();
  }

  // (both change the saved course under the editor: not over unsaved work, and the course is loaded again after)
  const clean = () => {
    if (!ed.isDirty()) return true;
    ed.setStatus('Save your own changes first (or reload the page to drop them): this changes the saved course.');
    return false;
  };
  async function decide(answers) {
    const applying = answers.some((a) => a.do === 'apply');
    if (applying && !clean()) return;
    try {
      const r = await api('/decide', { answers });
      if (applying && r.applied) return ed.reload(`${r.applied} change${r.applied === 1 ? '' : 's'} applied${r.left.length ? `; ${r.left.length} no longer fit` : ''}`);
      if (applying) ed.setStatus(`Nothing applied: ${r.left[0] || 'they no longer fit the course'}`);
    } catch (err) { ed.setStatus(err.message); }
    refresh();
  }
  const spot = (o) => { const pad = Math.max(40, (o.r || 10) * 2.5); ed.fit(o.pts?.length ? o.pts : [[o.x - pad, o.z - pad], [o.x + pad, o.z + pad]]); };

  $('a-pending').addEventListener('click', (e) => {
    const b = e.target.closest('button[data-do]'), li = e.target.closest('li[data-id]');
    if (!li) return;
    const o = state.pending.find((x) => x.id === li.dataset.id);
    if (!o) return;
    picked = o.id;
    if (!b || b.dataset.do === 'show') { if (Number.isFinite(o.x)) spot(o); render(); return; }
    decide([{ id: o.id, do: b.dataset.do }]);
  });
  $('a-sets').addEventListener('click', async (e) => {
    const b = e.target.closest('button[data-do]'), box = e.target.closest('[data-set]'), li = e.target.closest('li[data-id]');
    if (!box) return;
    const s = state.sets.find((x) => x.id === box.dataset.set);
    if (!s) return;
    if (b?.dataset.do === 'fold') { if (open.has(s.id)) open.delete(s.id); else open.add(s.id); return render(); }
    if (b?.dataset.do === 'undo') {
      const later = state.sets.slice(0, state.sets.indexOf(s)).filter((x) => !x.undone).length;
      if (!clean() || !confirm(`Put the course back as it was before these ${s.made} changes${later ? `? That also takes back the ${later} change set${later === 1 ? '' : 's'} made after them.` : '?'}`)) return;
      try { await api('/undo', { id: s.id }); ed.reload('Taken back'); } catch (err) { ed.setStatus(err.message); refresh(); }
      return;
    }
    if (li) {
      picked = li.dataset.id;
      const ch = s.changes?.[+picked.split(':')[1] - (s.look?.length || 0)];
      if (ch && Number.isFinite(ch.x)) spot(ch);
      render();
    }
  });
  $('a-approve').onchange = async (e) => { try { await api('/approve', { on: e.target.checked }); } catch (err) { ed.setStatus(err.message); } refresh(); };
  $('a-mark').onchange = () => ed.draw();
  $('a-reload').onclick = () => { if (!ed.isDirty() || confirm('Load the course again? Your unsaved changes here will be lost.')) ed.reload(); };
  // (how to connect one, written for this copy of the helper)
  const command = `claude mcp add --transport http openteegolf ${location.origin}/mcp`;
  $('a-command').textContent = command;
  $('a-copy').onclick = async () => {
    try { await navigator.clipboard.writeText(command); ed.setStatus('Copied: paste it in a terminal'); } catch {
      const r = document.createRange(); r.selectNodeContents($('a-command'));
      const sel = getSelection(); sel.removeAllRanges(); sel.addRange(r);
      ed.setStatus('Press Ctrl+C to copy');
    }
  };
  $('assist').addEventListener('toggle', () => { if ($('assist').open) refresh(); else clearTimeout(timer); ed.draw(); });
  refresh();

  const ring = (ctx, o, scale, colour, dash, thick) => {
    ctx.strokeStyle = colour; ctx.lineWidth = thick ? 3.5 : 2; ctx.setLineDash(dash);
    ctx.beginPath();
    if (o.pts?.length) { o.pts.forEach(([x, z], i) => { const [sx, sy] = ed.toScreen(x, z); if (i) ctx.lineTo(sx, sy); else ctx.moveTo(sx, sy); }); ctx.closePath(); }
    else { const [sx, sy] = ed.toScreen(o.x, o.z); ctx.arc(sx, sy, Math.max(7, (o.r || 4) * scale + 3), 0, 7); }
    ctx.stroke(); ctx.setLineDash([]);
    // (a small diamond at its middle: found even where the ring is a few pixels)
    const [cx, cy] = ed.toScreen(o.x, o.z);
    ctx.fillStyle = colour; ctx.beginPath(); ctx.moveTo(cx, cy - 4); ctx.lineTo(cx + 4, cy); ctx.lineTo(cx, cy + 4); ctx.lineTo(cx - 4, cy); ctx.closePath(); ctx.fill();
  };
  return {
    // Whether the assistant changed the saved course after the editor loaded it (asked afresh)
    async changedSince() { try { state = await api(); } catch { return false; } if (stale()) render(); return stale(); },
    // Its changes marked on the map, while the panel is open: made (pink; taken out, red), waiting (dashed)
    drawOverlay(ctx, scale) {
      if (!$('assist').open || !$('a-mark').checked) return;
      for (const s of state.sets) {
        if (s.undone) continue;
        (s.changes || []).forEach((ch, k) => { if (Number.isFinite(ch.x)) ring(ctx, ch, scale, takesOut(ch.type) ? GONE : MADE, takesOut(ch.type) ? [2, 3] : [], picked === `${s.id}:${k + (s.look?.length || 0)}`); });
      }
      for (const o of state.pending) if (Number.isFinite(o.x)) ring(ctx, o, scale, WAITS, [6, 4], picked === o.id);
    },
  };
}
