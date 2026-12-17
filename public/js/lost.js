// Recreate a lost course (public/lost.html; the server's side is lib/lostcourse.js).
// 1. a name, a position and the old photo make a project
// 2. spots that haven't changed are pinned on the photo and on today's map: the photo's placement;
//    each hole's line (tee, bends, green) is clicked on the photo
// 3. it's built like any course: in the game's queue (the helper), or here
/* global L */
import { mountTerrain } from './terrain-files.js';

const $ = (id) => document.getElementById(id);
const api = async (url, opt = {}) => {
  const r = await fetch(url, { ...opt, headers: { 'Content-Type': 'application/json', ...(opt.headers || {}) } });
  const j = await r.json().catch(() => ({}));
  if (!r.ok || j.error) throw new Error(j.error || `HTTP ${r.status}`);
  return j;
};
const esc = (s) => String(s ?? '').replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

// ------------------------------------------------------------------ position: decimal or degrees/minutes/seconds

export function parsePosition(text) {
  const t = String(text || '').trim().replace(/[′’]/g, "'").replace(/[″”]/g, '"').replace(/''/g, '"');
  // degrees, minutes, seconds with N/S E/W
  const dms = [...t.matchAll(/(-?\d+(?:\.\d+)?)\s*°\s*(?:(\d+(?:\.\d+)?)\s*'\s*)?(?:(\d+(?:\.\d+)?)\s*"\s*)?([NSEWnsew])?/g)];
  if (dms.length >= 2) {
    const val = (m) => { const v = Math.abs(+m[1]) + (+m[2] || 0) / 60 + (+m[3] || 0) / 3600; const neg = +m[1] < 0 || /[SWsw]/.test(m[4] || ''); return { v: neg ? -v : v, h: (m[4] || '').toUpperCase() }; };
    let [a, b] = dms.slice(0, 2).map(val);
    if (/[EW]/.test(a.h) && /[NS]/.test(b.h)) [a, b] = [b, a];
    return { lat: a.v, lon: b.v };
  }
  const nums = t.match(/-?\d+(?:\.\d+)?/g);
  if (nums?.length >= 2) {
    let lat = +nums[0], lon = +nums[1];
    if (/[Ss]\b/.test(t)) lat = -Math.abs(lat);
    if (/[Ww]\b/.test(t)) lon = -Math.abs(lon);
    return { lat, lon };
  }
  return null;
}

// ------------------------------------------------------------------ step 1: projects

async function listProjects() {
  const { projects } = await api('/api/lost');
  $('projects').innerHTML = projects.length ? `<h3 style="margin:8px 0 0;font-size:14px">Your lost courses</h3>${projects.map((p) => `
    <div class="result"><div class="info"><b>${esc(p.name)}</b> <span class="muted small">${esc([p.location, p.year].filter(Boolean).join(' · '))}</span><br>
      <span class="muted small">${p.pins} pinned spot${p.pins === 1 ? '' : 's'}, ${p.holes} hole${p.holes === 1 ? '' : 's'}${p.courseId ? ' · built' : ''}</span></div>
      <button data-open="${p.id}">Open</button><button data-del="${p.id}">Delete</button></div>`).join('')}` : '';
}
$('projects').addEventListener('click', async (e) => {
  const o = e.target.dataset.open, d = e.target.dataset.del;
  if (o) openProject(o);
  if (d && confirm('Delete this lost course\'s photo, pins and holes? (A course already built from it stays.)')) { await api(`/api/lost/${d}`, { method: 'DELETE' }); listProjects(); }
});

// Any image the browser can show, as a JPEG (data URL), at most 8000 px a side
async function asJpeg(file) {
  const bmp = await createImageBitmap(file);
  const s = Math.min(1, 8000 / Math.max(bmp.width, bmp.height));
  const c = document.createElement('canvas');
  c.width = Math.round(bmp.width * s); c.height = Math.round(bmp.height * s);
  c.getContext('2d').drawImage(bmp, 0, 0, c.width, c.height);
  return c.toDataURL('image/jpeg', 0.93);
}

$('n-go').addEventListener('click', async () => {
  const msg = $('n-msg');
  msg.textContent = '';
  const pos = parsePosition($('n-pos').value), file = $('n-photo').files[0];
  if (!$('n-name').value.trim()) { msg.textContent = 'Give the course a name.'; return; }
  if (!pos || !Number.isFinite(pos.lat) || !Number.isFinite(pos.lon)) { msg.textContent = 'Give where it is: latitude and longitude, e.g. 41°26\'58"N 86°14\'27"W.'; return; }
  if (!file) { msg.textContent = 'Choose the old photo.'; return; }
  $('n-go').disabled = true;
  try {
    const photo = await asJpeg(file);
    const p = await api('/api/lost', { method: 'POST', body: JSON.stringify({ name: $('n-name').value.trim(), location: $('n-loc').value.trim(), year: $('n-year').value.trim(), lat: pos.lat, lon: pos.lon, photo }) });
    await listProjects();
    openProject(p.id);
  } catch (err) { msg.textContent = err.message; }
  finally { $('n-go').disabled = false; }
});

// ------------------------------------------------------------------ step 2: pins and holes

let P = null;              // the project (as the server has it, with its fit)
let mode = 'pins';
let waiting = null;        // a spot clicked on the photo, waiting for its spot on today's map
let drawing = null;        // the hole being clicked: [[u, v], ...]
let selHole = -1;
let photoMap = null, todayMap = null, photoLayer = null, overlay = null;
const layers = { photo: null, today: null };

// localFrame (lib/realdata.js): metres east/north round the project's position
const frameOf = (lat0, lon0) => {
  const mLat = 111132.92 - 559.82 * Math.cos((2 * lat0 * Math.PI) / 180), mLon = 111412.84 * Math.cos((lat0 * Math.PI) / 180);
  return { toLL: ([e, n]) => [lat0 + n / mLat, lon0 + e / mLon] };
};
// photo pixel -> lat/lon by the fit (null until there's one)
const pxToLL = (q) => {
  const a = P?.fit?.affine;
  if (!a) return null;
  return frameOf(P.lat, P.lon).toLL([a[0] + a[1] * q[0] + a[2] * q[1], a[3] + a[4] * q[0] + a[5] * q[1]]);
};
// photo pixel <-> the photo pane's coordinates (CRS.Simple: lat = -v, lng = u)
const pxLL = ([u, v]) => L.latLng(-v, u);
const llPx = (ll) => [Math.round(ll.lng * 100) / 100, Math.round(-ll.lat * 100) / 100];

const refreshTerrain = mountTerrain($('terrain'), () => (P ? { lat: P.lat, lon: P.lon } : null));

async function openProject(id) {
  P = await api(`/api/lost/${id}`);
  $('start-card').classList.add('hidden');
  $('work-card').classList.remove('hidden');
  $('build-card').classList.remove('hidden');
  refreshTerrain();
  $('w-title').textContent = `2. ${P.name}: line up the photo, then click the holes`;
  waiting = null; drawing = null; selHole = -1;
  const { w, h } = P.photo;
  if (!photoMap) {
    photoMap = L.map('photo-map', { crs: L.CRS.Simple, minZoom: -5, maxZoom: 4, zoomSnap: 0.25, attributionControl: false, doubleClickZoom: false });
    todayMap = L.map('today-map', { zoomAnimation: false, maxZoom: 20, doubleClickZoom: false });
    L.tileLayer('https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}', { maxZoom: 20, maxNativeZoom: 19, attribution: 'Imagery © Esri, Maxar, Earthstar Geographics' }).addTo(todayMap);
    photoMap.on('click', onPhotoClick);
    photoMap.on('dblclick', () => { if (mode === 'holes') finishHole(); });
    todayMap.on('click', onTodayClick);
    todayMap.on('zoomend viewreset resize', placeOverlay);
    layers.photo = L.layerGroup().addTo(photoMap);
    layers.today = L.layerGroup().addTo(todayMap);
  }
  if (photoLayer) photoLayer.remove();
  photoLayer = L.imageOverlay(`/api/lost/${P.id}/photo?t=${Date.now()}`, [pxLL([0, h]), pxLL([w, 0])]).addTo(photoMap);
  photoMap.fitBounds([pxLL([0, h]), pxLL([w, 0])]);
  todayMap.setView([P.lat, P.lon], 16);
  setTimeout(() => { photoMap.invalidateSize(); todayMap.invalidateSize(); }, 50);
  makeOverlay();
  setMode(P.pins.length >= 2 && P.holes.length ? 'holes' : 'pins');
  draw();
}

$('w-close').addEventListener('click', () => {
  $('work-card').classList.add('hidden'); $('build-card').classList.add('hidden'); $('start-card').classList.remove('hidden');
  P = null; listProjects();
});

function setMode(m) {
  mode = m; waiting = null;
  if (m !== 'holes' && drawing) finishHole();
  $('m-pins').classList.toggle('on', m === 'pins');
  $('m-holes').classList.toggle('on', m === 'holes');
  $('w-help').innerHTML = m === 'pins'
    ? 'Click a spot on the <b>old photo</b> that is still there today (a road corner, a ditch bend, a house corner), then the same spot on <b>today\'s map</b>. Pin 3 or more, spread round the photo. Drag a pin to move it. Slide "Old photo on today\'s map" to check how it lines up.'
    : 'Click each hole on the <b>old photo</b> in order: its tee first, then any bend in the fairway, then the green. Double-click (or press Enter) on the green to finish the hole. Backspace takes back the last click. Pick each hole\'s par in the list if you know it.';
  draw();
}
$('m-pins').addEventListener('click', () => setMode('pins'));
$('m-holes').addEventListener('click', () => setMode('holes'));

function onPhotoClick(e) {
  const q = llPx(e.latlng);
  if (q[0] < 0 || q[1] < 0 || q[0] > P.photo.w || q[1] > P.photo.h) return;
  if (mode === 'pins') { waiting = q; draw(); return; }
  (drawing ||= []).push(q);
  draw();
}
function onTodayClick(e) {
  if (mode !== 'pins' || !waiting) return;
  P.pins.push({ px: waiting, ll: [e.latlng.lat, e.latlng.lng] });
  waiting = null;
  save();
}
// (a hole being redrawn: where it goes back, and its par)
let redo = null;
function finishHole() {
  if (!drawing) return;
  // (a double-click adds the same spot twice)
  const pts = drawing.filter((q, i) => !i || Math.hypot(q[0] - drawing[i - 1][0], q[1] - drawing[i - 1][1]) > 2);
  drawing = null;
  if (pts.length < 2) { draw(); return; }
  if (redo) { P.holes.splice(redo.i, 0, { par: redo.par, pts }); redo = null; } else P.holes.push({ par: null, pts });
  save();
}
document.addEventListener('keydown', (e) => {
  if (!P || e.target.tagName === 'INPUT' || e.target.tagName === 'SELECT') return;
  if (e.key === 'Enter' && mode === 'holes') finishHole();
  if (e.key === 'Escape') { drawing = null; waiting = null; draw(); }
  if (e.key === 'Backspace' && drawing) { drawing.pop(); if (!drawing.length) drawing = null; draw(); e.preventDefault(); }
});

let saveTimer = null;
function save() {
  draw();
  clearTimeout(saveTimer);
  saveTimer = setTimeout(async () => {
    try {
      const got = await api(`/api/lost/${P.id}`, { method: 'PUT', body: JSON.stringify({ pins: P.pins, holes: P.holes }) });
      P.fit = got.fit;
      draw();
    } catch (err) { $('w-help').innerHTML = `<span class="bad">${esc(err.message)}</span>`; }
  }, 150);
}

const pinIcon = (n, wait = false) => L.divIcon({ className: '', html: `<div class="pinmark${wait ? ' wait' : ''}">${n}</div>`, iconSize: [22, 22], iconAnchor: [11, 11] });
const HOLE_COLOUR = '#ffe14a', SEL_COLOUR = '#ff6a3d';

function draw() {
  if (!P) return;
  layers.photo.clearLayers(); layers.today.clearLayers();
  // pins: draggable on both
  P.pins.forEach((q, i) => {
    const a = L.marker(pxLL(q.px), { icon: pinIcon(i + 1), draggable: true }).addTo(layers.photo);
    a.on('dragend', () => { q.px = llPx(a.getLatLng()); save(); });
    const b = L.marker(q.ll, { icon: pinIcon(i + 1), draggable: true }).addTo(layers.today);
    b.on('dragend', () => { const l = b.getLatLng(); q.ll = [l.lat, l.lng]; save(); });
  });
  if (waiting) L.marker(pxLL(waiting), { icon: pinIcon(P.pins.length + 1, true), interactive: false }).addTo(layers.photo);
  // holes: on the photo, and on today's map once it's lined up
  const holeLine = (pts, colour, n, group, toLL) => {
    const lls = pts.map(toLL);
    if (lls.some((x) => !x)) return;
    L.polyline(lls, { color: colour, weight: 3, opacity: 0.95, interactive: false }).addTo(group);
    L.circleMarker(lls[0], { radius: 5, color: '#fff', weight: 2, fillColor: '#3b8fd9', fillOpacity: 1, interactive: false }).addTo(group);
    L.circleMarker(lls[lls.length - 1], { radius: 6, color: '#fff', weight: 2, fillColor: '#e33', fillOpacity: 1, interactive: false }).addTo(group);
    if (n) L.marker(lls[0], { icon: L.divIcon({ className: '', html: `<div class="holemark">${n}</div>`, iconSize: [20, 14], iconAnchor: [-6, 16] }), interactive: false }).addTo(group);
  };
  P.holes.forEach((hh, i) => {
    const c = i === selHole ? SEL_COLOUR : HOLE_COLOUR;
    holeLine(hh.pts, c, i + 1, layers.photo, pxLL);
    holeLine(hh.pts, c, i + 1, layers.today, pxToLL);
  });
  if (drawing) {
    L.polyline(drawing.map(pxLL), { color: '#7ff', weight: 3, dashArray: '6 5', interactive: false }).addTo(layers.photo);
    drawing.forEach((q) => L.circleMarker(pxLL(q), { radius: 4, color: '#7ff', interactive: false }).addTo(layers.photo));
  }
  // lists
  const fit = P.fit;
  $('fit').innerHTML = fit?.error ? `<span class="bad">${esc(fit.error)}</span>`
    : fit ? `<span class="${fit.rms > 15 ? 'bad' : 'good'}">agree to about ${fit.rms} m</span> <span class="muted">(${fit.mPerPx} m per photo pixel)</span>` : '';
  $('pin-list').innerHTML = P.pins.map((q, i) => `<div class="it"><span class="pinmark" style="display:inline-grid">${i + 1}</span><span class="grow">${q.ll[0].toFixed(6)}, ${q.ll[1].toFixed(6)}${fit?.errors?.[i] != null ? ` <span class="${fit.errors[i] > 15 ? 'bad' : 'muted'}">off by ${fit.errors[i]} m</span>` : ''}</span><button data-unpin="${i}">Remove</button></div>`).join('')
    || '<span class="muted">None yet.</span>';
  const len = (hh) => {
    const lls = hh.pts.map(pxToLL);
    if (lls.some((x) => !x)) return null;
    let m = 0;
    for (let k = 1; k < lls.length; k++) m += todayMap.distance(lls[k - 1], lls[k]);
    return Math.round(m * 1.0936);
  };
  $('hole-list').innerHTML = P.holes.map((hh, i) => {
    const y = len(hh);
    return `<div class="it${i === selHole ? ' sel' : ''}" data-sel="${i}"><b>${i + 1}</b><span class="grow">${y ? `${y} yards` : ''}</span>
      <select data-par="${i}"><option value="">Par: guess</option>${[3, 4, 5, 6].map((n) => `<option value="${n}"${hh.par === n ? ' selected' : ''}>Par ${n}</option>`).join('')}</select>
      <button data-up="${i}" ${i ? '' : 'disabled'}>Up</button><button data-redo="${i}">Redraw</button><button data-delhole="${i}">Remove</button></div>`;
  }).join('') || '<span class="muted">None yet.</span>';
  $('hole-sum').textContent = P.holes.length ? `${P.holes.length} hole${P.holes.length === 1 ? '' : 's'}${P.holes.every((hh) => hh.par) ? `, par ${P.holes.reduce((s, hh) => s + hh.par, 0)}` : ''}` : '';
  placeOverlay();
}

$('pin-list').addEventListener('click', (e) => {
  const i = e.target.dataset.unpin;
  if (i != null) { P.pins.splice(+i, 1); save(); }
});
$('hole-list').addEventListener('change', (e) => {
  const i = e.target.dataset.par;
  if (i != null) { P.holes[+i].par = +e.target.value || null; save(); }
});
$('hole-list').addEventListener('click', (e) => {
  const d = e.target.dataset;
  if (d.delhole != null) { P.holes.splice(+d.delhole, 1); selHole = -1; save(); return; }
  if (d.up != null) { const i = +d.up; [P.holes[i - 1], P.holes[i]] = [P.holes[i], P.holes[i - 1]]; selHole = i - 1; save(); return; }
  if (d.redo != null) {
    // (clicked again: the new line takes its place)
    const i = +d.redo, par = P.holes[i].par;
    P.holes.splice(i, 1);
    selHole = -1;
    setMode('holes');
    redo = { i, par };
    $('w-help').innerHTML = `Click hole ${i + 1} again on the old photo: tee, bends, green, then double-click. It goes back in as hole ${i + 1}.`;
    draw();
    return;
  }
  const row = e.target.closest('[data-sel]');
  if (row && e.target.tagName !== 'SELECT') {
    selHole = +row.dataset.sel === selHole ? -1 : +row.dataset.sel;
    draw();
    const hh = P.holes[selHole];
    if (hh) photoMap.panTo(pxLL(hh.pts[Math.floor(hh.pts.length / 2)]));
  }
});
// ------------------------------------------------------------------ the old photo laid on today's map

function makeOverlay() {
  if (overlay) overlay.remove();
  const img = document.createElement('img');
  img.src = `/api/lost/${P.id}/photo?t=${Date.now()}`;
  Object.assign(img.style, { position: 'absolute', left: '0', top: '0', transformOrigin: '0 0', pointerEvents: 'none', maxWidth: 'none', width: `${P.photo.w}px`, height: `${P.photo.h}px` });
  img.className = 'leaflet-zoom-hide';
  todayMap.getPanes().overlayPane.appendChild(img);
  overlay = img;
  img.onload = placeOverlay;
}
function placeOverlay() {
  if (!overlay || !P) return;
  const op = +$('ov').value / 100, a = pxToLL([0, 0]);
  overlay.style.display = op > 0 && a ? '' : 'none';
  if (!(op > 0 && a)) return;
  const { w, h } = P.photo;
  const p0 = todayMap.latLngToLayerPoint(a), p1 = todayMap.latLngToLayerPoint(pxToLL([w, 0])), p2 = todayMap.latLngToLayerPoint(pxToLL([0, h]));
  overlay.style.opacity = op;
  overlay.style.transform = `matrix(${(p1.x - p0.x) / w}, ${(p1.y - p0.y) / w}, ${(p2.x - p0.x) / h}, ${(p2.y - p0.y) / h}, ${p0.x}, ${p0.y})`;
}
$('ov').addEventListener('input', placeOverlay);

// ------------------------------------------------------------------ step 3: build

$('b-go').addEventListener('click', async () => {
  if (drawing) finishHole();
  clearTimeout(saveTimer);
  $('b-msg').className = 'help';
  $('b-log').textContent = '';
  try {
    await api(`/api/lost/${P.id}`, { method: 'PUT', body: JSON.stringify({ pins: P.pins, holes: P.holes }) });
    const r = await api(`/api/lost/${P.id}/build`, { method: 'POST', body: '{}' });
    if (r.item) {
      $('b-msg').textContent = r.already ? 'Already in the game\'s course queue.' : 'Added to the game\'s course queue: it builds in the background and shows in the game\'s course list when it\'s ready. You can close this page.';
      return;
    }
    $('b-msg').textContent = 'Building…';
    const es = new EventSource('/api/events');
    es.addEventListener('build', (ev) => {
      const d = JSON.parse(ev.data);
      if (d.jobId !== r.jobId) return;
      if (d.msg) { $('b-log').textContent += `${d.msg}\n`; $('b-log').scrollTop = 1e9; }
      if (d.done) { es.close(); $('b-msg').innerHTML = `<span class="good">Built: ${esc(d.courseId)}.</span> Check its shapes in the course editor.`; }
      if (d.error) { es.close(); $('b-msg').innerHTML = `<span class="bad">${esc(d.error)}</span>`; }
    });
  } catch (err) { $('b-msg').innerHTML = `<span class="bad">${esc(err.message)}</span>`; }
});

listProjects().catch(() => {});
const want = new URLSearchParams(location.search).get('project');
if (want) openProject(want).catch(() => {});
