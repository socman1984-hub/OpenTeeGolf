// Your own terrain files (GeoTIFF heights; the server's side is lib/terrainfiles.js): listed, added and
// removed, on the course builder's page and the lost course page. A build uses them where they cover
// the course.
//   mountTerrain(box, () => ({ lat, lon }) or null)  ->  refresh()

const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const km = (m) => (m >= 1000 ? `${(m / 1000).toFixed(1)} km` : `${m} m`);

export function mountTerrain(box, where = () => null) {
  box.innerHTML = `
    <div class="results" data-list></div>
    <div class="row left" style="margin-top:10px;align-items:center;flex-wrap:wrap">
      <input type="file" accept=".tif,.tiff,image/tiff" data-file>
      <button data-add>Add terrain file</button>
      <span class="muted small" data-msg></span>
    </div>`;
  const list = box.querySelector('[data-list]'), msg = box.querySelector('[data-msg]'), input = box.querySelector('[data-file]'), add = box.querySelector('[data-add]');
  const say = (text, bad = false) => { msg.textContent = text; msg.style.color = bad ? '#ff9d7a' : ''; };

  async function refresh() {
    const at = where();
    const q = at && Number.isFinite(at.lat) && Number.isFinite(at.lon) ? `?lat=${at.lat}&lon=${at.lon}` : '';
    let files = [];
    try { files = (await (await fetch(`/api/terrain${q}`)).json()).files || []; } catch { /* shown empty */ }
    list.innerHTML = files.map((f) => `
      <div class="result"><div class="info"><b>${esc(f.name)}</b>
        <small>${f.error ? `<span style="color:#ff9d7a">Can't be used: ${esc(f.error)}</span>`
    : `${esc(f.crs)} · ${f.resolution} m · ${km(f.widthM)} × ${km(f.heightM)} · ${f.mb} MB${f.covers === true ? ' · <span style="color:#8fe0a0">covers this course</span>' : f.covers === false ? ' · <span style="color:#ff9d7a">doesn\'t reach this course</span>' : ''}`}</small></div>
        <div class="actions"><button data-del="${esc(f.name)}">Remove</button></div></div>`).join('');
  }

  add.addEventListener('click', async () => {
    const file = input.files[0];
    if (!file) { say('Choose a GeoTIFF file first.', true); return; }
    add.disabled = true;
    say(`Adding ${file.name}…`);
    try {
      const r = await fetch(`/api/terrain/${encodeURIComponent(file.name)}`, { method: 'PUT', body: file });
      const j = await r.json().catch(() => ({}));
      if (!r.ok || j.error) throw new Error(j.error || `HTTP ${r.status}`);
      input.value = '';
      say(`Added ${j.name}. The next build or update of a course it covers uses it.`);
    } catch (err) { say(err.message, true); }
    add.disabled = false;
    refresh();
  });
  list.addEventListener('click', async (e) => {
    const name = e.target.dataset.del;
    if (!name || !confirm(`Remove ${name}? (Courses already built with it stay as they are.)`)) return;
    await fetch(`/api/terrain/${encodeURIComponent(name)}`, { method: 'DELETE' });
    say('');
    refresh();
  });
  refresh();
  return refresh;
}
