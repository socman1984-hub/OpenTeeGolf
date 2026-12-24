// The courses, offered to an AI assistant the player already has (Claude Code, Claude Desktop,
// Codex...) as a Model Context Protocol server: tools only. The assistant runs on the player's own
// subscription, in its own app; the game never sees a login or a key. It looks at a course (its
// holes, the aerial photo, what is built, photos of the real course) and changes it through tools
// that check each change as the course editor's Save does - it is never handed the course files.
//
// Every edit_course call is a change set: what the course held before is kept beside its imagery
// (<course>.sat/mcp/), so the player can take a set back (undo_changes) - it and every later one.
// Each change of a set is kept too (what, where, why), for the course editors to mark on the map:
// what the assistant did, told apart from what was there. And the player can have the assistant's
// changes wait to be approved (the editors' "Ask me first", or edit_course's mode "suggest"): they
// are checked and kept as pending, and nothing changes until the player approves them.
//
// Two ways in, the same tools:
//   http    POST /mcp on the helper (server.js), from this computer only
//   stdio   node mcp-stdio.js (for apps that start a program rather than call a URL)
// Protocol: MCP revisions 2024-11-05 to 2025-11-25 (initialize, tools/list, tools/call, ping).
// A client speaking a newer one is told which are supported, and falls back.
//
// Course space: x east, z north, metres (lib/builder.js).

import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import net from 'node:net';
import dns from 'node:dns/promises';
import { geoFor } from './imagery.js';
import {
  holeList, builtThings, aerialJpeg, fromPx, toPx, readRefs, refsState, refFile, addPhoto, updatePhoto, findPhotos, refsJob,
  forSending, readAnswer, addWishes, wishlistText, clearWishlist,
} from './photoref.js';
import { TREE_SPECIES, TREE_MIXES } from '../public/js/treeplace.js';
import { BUILDING_TYPES, REMOVED, buildingKey, buildingTest, footprintInfo } from '../public/js/buildingtypes.js';
import { MOW_PATTERNS, GRASS_RANGE, nearestGrass, courseGrass, courseMowing, courseSurface, surfaceData, grassCm } from '../public/js/mowing.js';

export const MCP_VERSIONS = ['2025-11-25', '2025-06-18', '2025-03-26', '2024-11-05'];
const COURSE_EXT = '.course.json';
const VIEW_PX = 784;            // an aerial view's longest side (28 x 28)
const MAX_CHANGES = 200;        // in one edit_course call
const KEEP_SETS = 20;           // change sets a course keeps
const SPECIES = [...TREE_MIXES.filter((m) => m.id !== 'auto'), ...TREE_SPECIES].map((s) => s.id);
const BUILDINGS = BUILDING_TYPES.map((t) => t.id);
const MOWS = MOW_PATTERNS.map((p) => p.id);
const CHANGE_TYPES = ['add_tree', 'add_tree_area', 'remove_trees', 'tall_grass', 'clear_tall_grass', 'set_building', 'set_water', 'add_rocks'];
// The rocks' looks (the game's FOTGTreeDesign::RockModels; "game": the course's own stones)
const ROCK_LOOKS = ['game', 'mossy', 'grey', 'river', 'field', 'plains', 'volcanic'];
const MAX_ROCKS = 200;          // rocks one add_rocks change may lay
// (the parts of a course a change set can touch, and so what is kept of it beforehand)
const REAL_KEYS = ['userTrees', 'treeAreas', 'removedTrees', 'tallGrass', 'buildingTypes', 'rocks'];
const COURSE_KEYS = ['DefaultStimp', 'Mowing', 'Grass', 'Surface', 'TreesOff'];

const fin = Number.isFinite, r1 = (v) => Math.round(v * 10) / 10, r2 = (v) => Math.round(v * 100) / 100, r4 = (v) => Math.round(v * 1e4) / 1e4;
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
const pointInPoly = (poly, x, z) => {
  let inside = false;
  for (let i = 0, j = poly.length - 1; i < poly.length; j = i++) {
    const [xi, zi] = poly[i], [xj, zj] = poly[j];
    if (zi > z !== zj > z && x < ((xj - xi) * (z - zi)) / (zj - zi) + xi) inside = !inside;
  }
  return inside;
};
class Wrong extends Error {}    // (something the assistant can put right: told as the tool's result)

const INSTRUCTIONS = `Big Splash Golf is a golf simulator whose courses are built from maps and aerial photos of real courses. These tools let you make a built course look more like the real one.

Positions are in course space: x east, z north, in metres. view_course_area returns a north-up picture and the rule for turning a pixel on it into x and z; a change can give either x and z, or px and py on a view you were shown (pass that view's id as "view").

A good way to work: get_course first. Then, a hole at a time, view_course_area (layer "built" shows the trees and buildings the simulator already has, so you don't add what is there), look at photos of the real hole (list_reference_photos, view_reference_photo; find_reference_photos or add_reference_photo bring more in), and make the changes with edit_course. Only change what a photo or another good source shows; leave the rest. Give each edit_course call a note saying what it was based on.

What you can change: single trees and stands of trees (species, size, height), trees taken out, tall grass painted or cleared, rocks (one boulder, a pile such as rip-rap on a pond bank, or a line such as a stacked-stone wall), what a building is (or that it isn't there), whether water is a pond or a stream, and the course's look (green speed, rough and tall-grass height, mowing patterns, game or aerial-photo colours, tree species turned off). You cannot reshape the ground or move greens, bunkers, fairways and tees: the course editor does that. When a photo shows something the game has no way to build (a stone bridge, flower beds, a windmill), record it with log_cannot_build: the player sees that list on the course editor's AI assistant tab (Wish list for the developers), with a button that copies it for the Big Splash Golf Discord.

Every edit_course call can be taken back with undo_changes, and the course editor marks what you changed on its map. If the player has asked to approve changes first, edit_course says so: the changes then wait in the course editor and nothing has changed yet, so say that rather than that it is done. When you finish, tell the player what you changed and that the course editor (if open) must be reloaded to show it.`;

// ------------------------------------------------------------------ the tools, as the client is told them

const course = { type: 'string', description: 'The course id, from list_courses' };
const obj = (properties, required = []) => ({ type: 'object', properties, required, additionalProperties: false });
const images = { 'anthropic/maxResultSizeChars': 500000 };
const TOOLS = [
  { name: 'list_courses', title: 'List courses', read: true, description: 'The courses on this computer: id, name, location, holes.', inputSchema: obj({}) },
  { name: 'get_course', title: 'Read a course', read: true, description: 'A course in full: where it is, its extent in metres, each hole (tee, green, par, length), its look (green speed, grass heights, mowing, colours), the buildings and water with their positions, how many trees it has, its change sets, and the ids of the tree species and building types the game has.', inputSchema: obj({ course }, ['course']) },
  {
    name: 'view_course_area', title: 'Look at part of a course', read: true, _meta: images,
    description: 'A north-up picture of part of the course, with its scale and the rule for turning a pixel into x and z. layer "aerial" is the aerial photo of the real course; "built" is the same dimmed with the trees (green circles) and buildings (orange) the simulator has; "both" returns the two. Give a hole number, or a centre (x, z) with size_m, or neither for the whole course.',
    inputSchema: obj({ course, hole: { type: 'integer', minimum: 1 }, x: { type: 'number' }, z: { type: 'number' }, size_m: { type: 'number', minimum: 60, maximum: 3000, description: 'The width and height of the ground shown, with x and z (default 300)' }, layer: { type: 'string', enum: ['aerial', 'built', 'both'] } }, ['course']),
  },
  { name: 'list_reference_photos', title: 'List photos of the real course', read: true, description: 'The photos of the real course kept for it: id, caption, hole, where each was taken if known, and where it came from. Also whether a search is running.', inputSchema: obj({ course }, ['course']) },
  { name: 'view_reference_photo', title: 'Look at a photo of the real course', read: true, _meta: images, description: 'One of the course\'s reference photos, with what is known about it.', inputSchema: obj({ course, photo: { type: 'string', description: 'The photo id' } }, ['course', 'photo']) },
  { name: 'find_reference_photos', title: 'Find photos on the web', open: true, description: 'Looks for photos of the real course: freely licensed Wikimedia Commons pictures taken inside it, and the pictures on the course\'s own website. They are kept on this computer for you to look at. Takes up to two minutes.', inputSchema: obj({ course }, ['course']) },
  { name: 'add_reference_photo', title: 'Add a photo from a web address', open: true, description: 'Downloads a picture (JPEG or PNG) you found on the web and keeps it as a reference photo of the course. Say what it shows, the hole if you know it, and the page you found it on.', inputSchema: obj({ course, url: { type: 'string', description: 'The picture\'s own https address' }, caption: { type: 'string' }, hole: { type: 'integer', minimum: 1 }, page: { type: 'string', description: 'The web page the picture is on' }, credit: { type: 'string' } }, ['course', 'url']) },
  { name: 'place_reference_photo', title: 'Say where a photo was taken', description: 'Sets where on the course a reference photo was taken, which way the camera faced (degrees clockwise from north) and its hole, once you have worked them out.', inputSchema: obj({ course, photo: { type: 'string' }, x: { type: 'number' }, z: { type: 'number' }, heading: { type: 'number' }, hole: { type: 'integer', minimum: 1 } }, ['course', 'photo']) },
  {
    name: 'edit_course', title: 'Change a course', destructive: true,
    description: `Changes the course: up to ${MAX_CHANGES} placed changes and the course's look, as one change set that undo_changes can take back. Each change is checked; one that would change nothing (a tree where one stands, off the course, on a building) is left out and said. Placed changes take x and z in metres, or px and py on the view named by "view".\n`
      + 'add_tree: size small (8 m), medium (13 m) or large (20 m), species. add_tree_area: a circle (radius_m 5-80) or a polygon (points), density, species, height_min_m and height_max_m. remove_trees: radius_m 2-60. tall_grass and clear_tall_grass: radius_m 2-50. set_building: building is a type id, or "removed". set_water: water is "pond" (lies flat) or "stream" (runs downhill), banks true to cut banks for a stream. '
      + `add_rocks: rocks "single" (one boulder at x, z), "pile" (count stones, 2-${MAX_ROCKS}, within radius_m 1-20 of x, z: rip-rap, a rock garden) or "line" (stones side by side along points [[x, z], ...], rows 1-3 deep: a stacked-stone wall, a rock edge on a bank); rock_size_m 0.3-4 across (about 0.6 for wall stones, 1-2 for boulders); rock_look one of ${ROCK_LOOKS.join(', ')}. The game lays separate stones: a wall is a row of them, not a built wall.`,
    inputSchema: obj({
      course,
      note: { type: 'string', description: 'What these changes are and what they were based on (shown to the player)' },
      mode: { type: 'string', enum: ['apply', 'suggest'], description: '"suggest" leaves the changes for the player to approve one by one in the course editor instead of making them. The player can also require that, whatever is asked here.' },
      view: { type: 'string', description: 'The id of the view that px and py are on' },
      changes: { type: 'array', maxItems: MAX_CHANGES, items: { type: 'object', required: ['type'], properties: {
        type: { type: 'string', enum: CHANGE_TYPES },
        x: { type: 'number' }, z: { type: 'number' }, px: { type: 'number' }, py: { type: 'number' },
        size: { type: 'string', enum: ['small', 'medium', 'large'] },
        species: { type: 'string', enum: SPECIES },
        radius_m: { type: 'number' },
        points: { type: 'array', description: 'A tree area\'s outline (3 to 80 points), or a line of rocks (2 to 40): [[x, z], ...] in metres', items: { type: 'array', items: { type: 'number' } } },
        density: { type: 'string', enum: ['sparse', 'medium', 'dense'] },
        height_min_m: { type: 'number' }, height_max_m: { type: 'number' },
        building: { type: 'string', enum: [...BUILDINGS, REMOVED] },
        water: { type: 'string', enum: ['pond', 'stream'] }, banks: { type: 'boolean' },
        rocks: { type: 'string', enum: ['single', 'pile', 'line'] }, count: { type: 'integer' }, rows: { type: 'integer' },
        rock_size_m: { type: 'number' }, rock_look: { type: 'string', enum: ROCK_LOOKS },
        why: { type: 'string' },
      } } },
      look: obj({
        green_speed: { type: 'number', description: 'Stimp, 6 to 15' },
        rough_height_cm: { type: 'number', description: `${grassCm('rough', GRASS_RANGE.rough.min)} to ${grassCm('rough', GRASS_RANGE.rough.max)}` },
        tall_grass_height_cm: { type: 'number', description: `${grassCm('native', GRASS_RANGE.native.min)} to ${grassCm('native', GRASS_RANGE.native.max)}` },
        fairway_mowing: { type: 'string', enum: MOWS }, green_mowing: { type: 'string', enum: MOWS },
        fairway_colours: { type: 'string', enum: ['game', 'photo'] }, green_colours: { type: 'string', enum: ['game', 'photo'] }, rough_colours: { type: 'string', enum: ['game', 'photo'] },
        trees_off: { type: 'array', items: { type: 'string', enum: TREE_SPECIES.map((s) => s.id) }, description: 'Species that don\'t grow on this course: the game grows others in their place. The whole list.' },
      }),
    }, ['course', 'note']),
  },
  { name: 'list_changes', title: 'List change sets', read: true, description: 'The change sets made to a course through these tools, newest first, each with its changes, and the changes still waiting for the player to approve.', inputSchema: obj({ course }, ['course']) },
  { name: 'undo_changes', title: 'Take a change set back', destructive: true, description: 'Puts the course back as it was before a change set - which also takes back every change set made after it. Without an id: the latest one.', inputSchema: obj({ course, id: { type: 'string' } }, ['course']) },
  { name: 'log_cannot_build', title: 'Record what the game can\'t build', description: 'Records things a photo of the real course shows that the game has no way to build, for the developers. One entry per kind of thing, not per sighting.', inputSchema: obj({ course, items: { type: 'array', maxItems: 40, items: obj({ what: { type: 'string' }, where: { type: 'string', description: 'Where on the course' }, why: { type: 'string', description: 'What the game is missing' }, photo: { type: 'string', description: 'The reference photo that shows it' } }, ['what']) } }, ['course', 'items']) },
  { name: 'get_wish_list', title: 'Read the wish list', read: true, description: 'What has been recorded that the game can\'t build, written out for the player to paste into the Big Splash Golf Discord. The player also has it on the course editor\'s AI assistant tab, with Copy for Discord.', inputSchema: obj({ course }, ['course']) },
];
const GAME_TOOLS = [
  { name: 'put_course_in_game', title: 'Put the course in the game', description: 'Starts writing the course out for the Unreal game, with the changes made so far (the web game shows them without this). Takes several minutes; game_export_status says how it is going.', inputSchema: obj({ course }, ['course']) },
  { name: 'game_export_status', title: 'How the export is going', read: true, description: 'Whether a course is being written out for the Unreal game, and how far along it is.', inputSchema: obj({}) },
];

// ------------------------------------------------------------------ pictures and views

const extentOf = (grid) => ({ minX: grid.minX, minZ: grid.minZ, maxX: grid.minX + (grid.nx - 1) * grid.cell, maxZ: grid.minZ + (grid.nz - 1) * grid.cell });
const image = (buf, mimeType = 'image/jpeg') => ({ type: 'image', data: Buffer.from(buf).toString('base64'), mimeType });
const viewId = (a) => [a.minX, a.minZ, a.maxX, a.maxZ, a.w, a.h].join(',');
export function viewFromId(id) {
  const v = String(id || '').split(',').map(Number);
  if (v.length !== 6 || !v.every(fin) || v[2] <= v[0] || v[3] <= v[1] || v[4] < 1 || v[5] < 1) return null;
  return { minX: v[0], minZ: v[1], maxX: v[2], maxZ: v[3], w: v[4], h: v[5] };
}
// The ground a view shows: a hole with room round it, a square round a point, or the whole course
export function viewArea(c, { hole, x, z, size_m: size }) {
  const e = extentOf(c.grid);
  let box;
  if (Number.isInteger(hole)) {
    const h = c.holes.find((q) => q.number === hole);
    if (!h) throw new Wrong(`This course has no hole ${hole}`);
    const cx = (h.tee.x + h.green.x) / 2, cz = (h.tee.z + h.green.z) / 2;
    const half = Math.max(120, Math.max(Math.abs(h.tee.x - h.green.x), Math.abs(h.tee.z - h.green.z)) / 2 + 70);
    box = { minX: cx - half, maxX: cx + half, minZ: cz - half, maxZ: cz + half };
  } else if (fin(x) && fin(z)) {
    const half = clamp(fin(size) ? size : 300, 60, 3000) / 2;
    box = { minX: x - half, maxX: x + half, minZ: z - half, maxZ: z + half };
  } else box = { ...e };
  for (const k of Object.keys(box)) box[k] = Math.round(box[k]);
  if (box.maxX < e.minX || box.minX > e.maxX || box.maxZ < e.minZ || box.minZ > e.maxZ) throw new Wrong('That is off the course');
  const wM = box.maxX - box.minX, hM = box.maxZ - box.minZ, s = VIEW_PX / Math.max(wM, hM);
  return { ...box, w: Math.max(28, Math.round(wM * s)), h: Math.max(28, Math.round(hM * s)) };
}

// ------------------------------------------------------------------ a course, opened

export function createCourseMcp({ coursesDir, version = '', exportToGame = null, exportState = null, aerial = aerialJpeg, download = null, history = null, log = () => {} }) {
  const fileOf = (id) => {
    if (!/^[\w-]+$/.test(id || '')) return null;
    const f = path.join(coursesDir, id, id + COURSE_EXT);
    return fs.existsSync(f) ? f : null;
  };
  const readJson = (f) => JSON.parse(fs.readFileSync(f, 'utf8').replace(/^\uFEFF/, ''));
  function open(id) {
    const file = fileOf(String(id || ''));
    if (!file) throw new Wrong(`No course called "${id}": list_courses gives the ids`);
    const rf = file.slice(0, -COURSE_EXT.length) + '.real.json';
    if (!fs.existsSync(rf)) throw new Wrong('This course has no real-world data, so it can\'t be looked at or changed here');
    const data = readJson(file), real = readJson(rf), geo = geoFor(data, real);
    if (!geo || !real.grid) throw new Wrong('This course has no real-world data, so it can\'t be looked at or changed here');
    const sat = file.slice(0, -COURSE_EXT.length) + '.sat', holes = holeList(data);
    return {
      id, file, rf, sat, data, real, geo, grid: real.grid, holes,
      info: { name: data.CourseName || id, location: data.Location || '', lat: +data.CourseLat, lon: +data.CourseLong, osmType: data.GolfSimBuilder?.osmType, osmId: data.GolfSimBuilder?.osmId },
      ctx: { geo, grid: real.grid, holes },
      built() { return (this.things ||= builtThings(sat, real, holes)); },
    };
  }
  const waters = (c) => (c.real.features?.water || []).map((w, i) => ({ w, i })).filter(({ w }) => !w.hole && w.pts?.length >= 3);

  // ---------------------------------------------------------------- change sets

  const setsDir = (c) => path.join(c.sat, 'mcp');
  // The course's store: { approve, sets: [{ id, at, by, note, made, skipped, changes, look, undone? }],
  // pending: [{ id, at, by, note, text, why, x, z, r, change | look }] } (newest set first)
  const readStore = (c) => {
    let s = null;
    try { s = JSON.parse(fs.readFileSync(path.join(setsDir(c), 'changes.json'), 'utf8')); } catch { /* none yet */ }
    if (Array.isArray(s)) s = { sets: s };
    return { approve: false, sets: [], pending: [], ...(s || {}) };
  };
  const writeStore = (c, st) => { fs.mkdirSync(setsDir(c), { recursive: true }); fs.writeFileSync(path.join(setsDir(c), 'changes.json'), JSON.stringify(st, null, 1)); };
  const tidy = (t, n) => String(t || '').replace(/\s+/g, ' ').trim().slice(0, n);
  // Where a change is, for marking it on a map: { x, z, r } or { x, z, pts } (null: nowhere said)
  function whereOf(ch, view) {
    if (ch?.type === 'add_rocks' && ch.rocks === 'line' && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1]));
      if (pts.length < 2) return null;
      const x = pts.reduce((a, p) => a + p[0], 0) / pts.length, z = pts.reduce((a, p) => a + p[1], 0) / pts.length;
      return { x: r1(x), z: r1(z), r: r1(Math.max(2, ...pts.map((p) => Math.hypot(p[0] - x, p[1] - z))) + 1) };
    }
    if (ch?.type === 'add_tree_area' && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])).map((p) => [r1(p[0]), r1(p[1])]);
      if (pts.length < 3) return null;
      return { x: r1(pts.reduce((a, p) => a + p[0], 0) / pts.length), z: r1(pts.reduce((a, p) => a + p[1], 0) / pts.length), pts };
    }
    const p = fin(ch?.x) && fin(ch?.z) ? { x: ch.x, z: ch.z } : view && fin(ch?.px) && fin(ch?.py) ? fromPx(view, ch.px, ch.py) : null;
    if (!p) return null;
    const r = ch.type === 'add_rocks' ? (ch.rocks === 'pile' ? clamp(+ch.radius_m || 3, 1, 20) + 1 : 2)
      : { add_tree: { small: 3, medium: 4, large: 6 }[ch.size] || 4, set_building: 10, set_water: 12 }[ch.type] ?? clamp(+ch.radius_m || 10, 2, 80);
    return { x: r1(p.x), z: r1(p.z), r };
  }
  // A change as it's kept to be made later: in metres, and only what a change may hold
  const kept = (ch, at) => ({
    type: ch.type, ...(at.pts ? { points: at.pts } : { x: at.x, z: at.z }),
    ...(ch.type === 'add_rocks' && ch.rocks === 'line' && at.pts === undefined && Array.isArray(ch.points) ? { points: ch.points } : {}),
    ...Object.fromEntries(['size', 'species', 'radius_m', 'density', 'height_min_m', 'height_max_m', 'building', 'water', 'banks', 'rocks', 'count', 'rows', 'rock_size_m', 'rock_look'].filter((k) => ch[k] !== undefined && typeof ch[k] !== 'object').map((k) => [k, ch[k]])),
  });
  // Changes made on the course as one change set: { set, done, skipped, looked } (set null: nothing changed)
  function makeSet(c, { changes = [], look: l = null, view = null, by, note }) {
    const before = snapshot(c), done = [], skipped = [], records = [];
    const looked = l ? look(c, l) : [];
    // (what the look was before, for taking it back alone)
    const lookWas = looked.length ? JSON.parse(before).course : null;
    changes.forEach((ch, i) => {
      try {
        const un = {}, text = place(c, ch, view, un), at = whereOf(ch, view);
        done.push(`${i + 1}. ${text}`);
        records.push({ type: ch.type, text, ...(tidy(ch.why, 200) ? { why: tidy(ch.why, 200) } : {}), ...(at || {}), undo: un });
      } catch (err) {
        if (!(err instanceof Wrong)) throw err;
        skipped.push(`${i + 1}. ${ch?.type}: ${err.message}`);
      }
    });
    if (!done.length && !looked.length) return { set: null, done, skipped, looked };
    const set = { id: crypto.randomUUID().slice(0, 8), at: new Date().toISOString(), by: by || 'an assistant', note: tidy(note, 400), made: done.length + looked.length, skipped: skipped.length, changes: records, look: looked, ...(lookWas ? { lookWas } : {}) };
    fs.mkdirSync(setsDir(c), { recursive: true });
    fs.writeFileSync(path.join(setsDir(c), `${set.id}.json`), before);
    history?.before(c.id);
    const st = readStore(c);
    st.sets = [set, ...st.sets];
    for (const old of st.sets.splice(KEEP_SETS)) fs.rmSync(path.join(setsDir(c), `${old.id}.json`), { force: true });
    writeStore(c, st);
    save(c, { by: set.by, note: set.note });
    log(`${c.id}: change set ${set.id} by ${set.by}: ${set.made} made, ${set.skipped} left out`);
    return { set, done, skipped, looked };
  }
  // Changes checked and kept for the player to approve: nothing is changed
  function suggest(c, { changes = [], look: l = null, view = null, by, note }) {
    const done = [], skipped = [], items = [], at0 = new Date().toISOString();
    const item = (more) => ({ id: crypto.randomUUID().slice(0, 8), at: at0, by: by || 'an assistant', note: tidy(note, 400), ...more });
    if (l) { const said = look(c, l); if (said.length) { items.push(item({ type: 'look', text: `The course's look: ${said.join('; ')}`, look: l })); done.push(`Look: ${said.join('; ')}`); } }
    changes.forEach((ch, i) => {
      try {
        // (made on the course as read, which is never saved: that checks it, and each against those before it)
        const text = place(c, ch, view), at = whereOf(ch, view);
        done.push(`${i + 1}. ${text}`);
        items.push(item({ type: ch.type, text, ...(tidy(ch.why, 200) ? { why: tidy(ch.why, 200) } : {}), ...(at || {}), change: kept(ch, at) }));
      } catch (err) {
        if (!(err instanceof Wrong)) throw err;
        skipped.push(`${i + 1}. ${ch?.type}: ${err.message}`);
      }
    });
    if (items.length) { const st = readStore(c); st.pending = [...st.pending, ...items].slice(-600); writeStore(c, st); }
    log(`${c.id}: ${items.length} changes by ${by || 'an assistant'} wait for the player`);
    return { done, skipped };
  }
  function undo(c, setId) {
    const st = readStore(c), sets = st.sets, live = sets.filter((s) => !s.undone);
    const at = setId ? sets.findIndex((s) => s.id === setId) : sets.indexOf(live[0]);
    if (at < 0 || sets[at].undone) throw new Wrong(setId ? 'No such change set, or it was taken back already' : 'No change sets to take back');
    let before;
    try { before = JSON.parse(fs.readFileSync(path.join(setsDir(c), `${sets[at].id}.json`), 'utf8')); } catch { throw new Wrong('What the course held before that change set is no longer kept'); }
    for (const k of REAL_KEYS) { if (before.real[k] !== undefined) c.real[k] = before.real[k]; else delete c.real[k]; }
    if (before.water && c.real.features) c.real.features.water = before.water;
    for (const k of COURSE_KEYS) { if (before.course[k] !== undefined) c.data[k] = before.course[k]; else delete c.data[k]; }
    history?.before(c.id);
    const back = sets.slice(0, at + 1).filter((s) => !s.undone);
    for (const s of back) s.undone = new Date().toISOString();
    writeStore(c, st);
    save(c, { kind: 'takeback' });
    log(`${c.id}: ${back.length} change set(s) taken back`);
    return { back, to: sets[at].id };
  }
  // One change of a set taken out of the course, the rest left: by what it recorded doing (place's
  // un), or - a change from before changes recorded that - by what stands where it was made
  const sameItem = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  function guessUndo(c, rec) {
    if (!fin(rec.x) || !fin(rec.z)) return null;
    const d = (x, z) => Math.hypot(x - rec.x, z - rec.z);
    const nearest = (list, at, within) => {
      let best = null, bd = within;
      for (const q of list || []) { const p = at(q); if (p && d(p[0], p[1]) <= bd) { bd = d(p[0], p[1]); best = q; } }
      return best;
    };
    const mid = (pts) => [pts.reduce((a, p) => a + p[0], 0) / pts.length, pts.reduce((a, p) => a + p[1], 0) / pts.length];
    const real = c.real;
    if (rec.type === 'add_tree') { const item = nearest(real.userTrees, (t) => [t.x, t.z], 2); return item && { list: 'userTrees', item }; }
    if (rec.type === 'add_tree_area') { const item = nearest(real.treeAreas, (a) => (a.pts?.length >= 3 ? mid(a.pts) : null), 4); return item && { list: 'treeAreas', item }; }
    if (rec.type === 'tall_grass' || rec.type === 'clear_tall_grass') {
      const clear = rec.type === 'clear_tall_grass';
      const item = nearest((real.tallGrass || []).filter((g) => !!g.clear === clear && g.pts?.length === 1), (g) => g.pts[0], 2);
      return item && { list: 'tallGrass', item };
    }
    if (rec.type === 'remove_trees') {
      const marks = (real.removedTrees || []).filter((m) => d(m[0], m[1]) <= (rec.r || 10) + 0.5);
      return marks.length ? { removed: marks, userTrees: [] } : null;
    }
    return null;
  }
  function takeOne(c, rec) {
    const real = c.real, u = rec.undo && Object.keys(rec.undo).length ? rec.undo : guessUndo(c, rec);
    if (!u) throw new Wrong(rec.undo ? 'That change is no longer on the course' : 'That change can\'t be taken out by itself: Take back the whole set instead');
    if (u.list) {
      const L = real[u.list] || [], i = L.findIndex((q) => sameItem(q, u.item));
      if (i < 0) throw new Wrong('That change is no longer on the course');
      L.splice(i, 1);
    } else if (u.removed) {
      for (const m of u.removed) {
        const i = (real.removedTrees || []).findIndex((q) => Math.abs(q[0] - m[0]) < 0.01 && Math.abs(q[1] - m[1]) < 0.01);
        if (i >= 0) real.removedTrees.splice(i, 1);
      }
      if (u.userTrees?.length) (real.userTrees ||= []).push(...u.userTrees);
    } else if (u.building) {
      if (u.was == null) { if (real.buildingTypes) delete real.buildingTypes[u.building]; } else (real.buildingTypes ||= {})[u.building] = u.was;
    } else if (u.water !== undefined) {
      const list = real.features?.water || [];
      const w = sameItem(list[u.water]?.pts?.[0], u.first) ? list[u.water] : list.find((q) => sameItem(q.pts?.[0], u.first));
      if (!w) throw new Wrong('That water is no longer on the course');
      if (u.flow) w.flow = true; else delete w.flow;
      if (u.banks) w.banks = true; else delete w.banks;
    }
  }
  // The player's word on one change of a set (index, or 'look' for the set's look): keep it, or take it out
  function decideOne(c, setId, index, what) {
    const st = readStore(c), set = st.sets.find((q) => q.id === setId);
    if (!set || set.undone) throw new Wrong('No such change set, or it was taken back already');
    const now = new Date().toISOString();
    if (index === 'look') {
      if (!set.look?.length || set.lookRemoved) throw new Wrong('Nothing to decide');
      if (what === 'keep') set.lookKept = now;
      else {
        let before;
        try { before = JSON.parse(fs.readFileSync(path.join(setsDir(c), `${set.id}.json`), 'utf8')).course; } catch { throw new Wrong('What the look was before is no longer kept'); }
        for (const k of COURSE_KEYS) { if (before[k] !== undefined) c.data[k] = before[k]; else delete c.data[k]; }
        history?.before(c.id);
        set.lookRemoved = now; delete set.lookKept;
        writeStore(c, st);
        save(c, { kind: 'takeback' });
      }
    } else {
      const rec = set.changes?.[index];
      if (!rec || rec.removed) throw new Wrong('No such change, or it was taken out already');
      if (what === 'keep') rec.kept = now;
      else { takeOne(c, rec); history?.before(c.id); rec.removed = now; delete rec.kept; writeStore(c, st); save(c, { kind: 'takeback' }); }
    }
    writeStore(c, st);
    log(`${c.id}: change set ${set.id}, ${index}: ${what === 'keep' ? 'kept' : 'taken out'}`);
  }
  // ---- for the course editors (server.js: /api/courses/<id>/assistant)
  const editors = {
    // { approve, sets, pending }: what the assistant did, and what waits
    // (and the wish list: what the game can't build yet, written out to paste into the Discord)
    state(id) {
      const c = open(id), st = readStore(c), w = wishlistText(c.sat, c.info, version);
      return { approve: !!st.approve, sets: st.sets, pending: st.pending, wishlist: w };
    },
    clearWishlist(id) { return clearWishlist(open(id).sat); },
    approve(id, on) { const c = open(id), st = readStore(c); st.approve = !!on; writeStore(c, st); return { approve: st.approve }; },
    undo(id, setId) { const r = undo(open(id), setId); return { ok: true, undone: r.back.map((s) => s.id) }; },
    // Change sets put away (or back): only the list is tidier, the course is untouched.
    // { id, on } for one set; { id: 'undone', on: true } for every set taken back
    archive(id, b) {
      const c = open(id), st = readStore(c), on = b?.on !== false, now = new Date().toISOString();
      const which = b?.id === 'undone' ? st.sets.filter((q) => q.undone) : st.sets.filter((q) => q.id === String(b?.id || ''));
      if (!which.length) throw new Wrong(b?.id === 'undone' ? 'No change sets taken back' : 'No such change set');
      for (const q of which) { if (on) q.archived ||= now; else delete q.archived; }
      writeStore(c, st);
      return { ok: true, archived: on ? which.length : 0 };
    },
    // One change kept or taken out: { set, change: index | 'look', do: 'keep' | 'remove' }; change 'all'
    // with do 'keep': every change of the set not yet decided
    one(id, b) {
      if (b?.change === 'all' && b?.do === 'keep') {
        const c = open(id), st = readStore(c), set = st.sets.find((q) => q.id === String(b.set || ''));
        if (!set || set.undone) throw new Wrong('No such change set, or it was taken back already');
        const now = new Date().toISOString();
        for (const ch of set.changes || []) if (!ch.removed && !ch.kept) ch.kept = now;
        if (set.look?.length && !set.lookRemoved && !set.lookKept) set.lookKept = now;
        writeStore(c, st);
        return { ok: true };
      }
      const index = b?.change === 'look' ? 'look' : Number.isInteger(b?.change) ? b.change : -1;
      if (index === -1 || !['keep', 'remove'].includes(b?.do)) throw new Wrong('needs set, change and do ("keep" or "remove")');
      decideOne(open(id), String(b.set || ''), index, b.do);
      return { ok: true };
    },
    // The player's answers to what waits: [{ id, do: 'apply' | 'skip' }]. Those approved are made as
    // change sets (one for each call of the assistant's they came from) -> { applied, skipped, left }
    decide(id, list) {
      const c = open(id), st = readStore(c), answers = new Map((Array.isArray(list) ? list : []).map((a) => [a?.id, a?.do]));
      const yes = st.pending.filter((p) => answers.get(p.id) === 'apply'), no = st.pending.filter((p) => answers.get(p.id) === 'skip');
      const gone = new Set([...yes, ...no].map((p) => p.id)), left = [];
      let applied = 0;
      const groups = new Map();
      for (const p of yes) { const k = `${p.at}|${p.by}|${p.note}`; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(p); }
      // (pending dropped first: makeSet reads and writes the store itself)
      st.pending = st.pending.filter((p) => !gone.has(p.id));
      writeStore(c, st);
      for (const g of groups.values()) {
        const l = g.find((p) => p.type === 'look')?.look || null, changes = g.filter((p) => p.change).map((p) => ({ ...p.change, why: p.why }));
        const r = makeSet(c, { changes, look: l, by: g[0].by, note: g[0].note });
        applied += r.done.length + r.looked.length;
        left.push(...r.skipped);
      }
      return { applied, skipped: no.length, left };
    },
  };
  // (as text there and then: the changes that follow are made on these same lists)
  const snapshot = (c) => JSON.stringify({
    real: Object.fromEntries(REAL_KEYS.filter((k) => c.real[k] !== undefined).map((k) => [k, c.real[k]])),
    water: c.real.features?.water,
    course: Object.fromEntries(COURSE_KEYS.filter((k) => c.data[k] !== undefined).map((k) => [k, c.data[k]])),
  });
  // (the course kept as a version before and after, lib/history.js. Where a change set is made or taken
  // back, the store is written before this and after history.before: a version knows which sets it has)
  function save(c, kept = {}) {
    c.real.edited = new Date().toISOString();
    fs.writeFileSync(c.rf, JSON.stringify(c.real));
    fs.writeFileSync(c.file, JSON.stringify(c.data, null, 1));
    history?.after(c.id, { kind: 'assistant', ...kept });
  }

  // One placed change made on c.real: what it did (a sentence), or a Wrong saying why not
  // un: filled with what it did, for taking that one change back (takeOne)
  function place(c, ch, view, un = {}) {
    if (!CHANGE_TYPES.includes(ch?.type)) throw new Wrong(`unknown type "${ch?.type}"`);
    const e = extentOf(c.grid), real = c.real, built = c.built();
    const on = (x, z) => x >= e.minX && x <= e.maxX && z >= e.minZ && z <= e.maxZ;
    const kind = SPECIES.includes(ch.species) ? ch.species : '';
    if (ch.species && !kind) throw new Wrong(`"${ch.species}" isn't a species the game has`);
    if (ch.type === 'add_rocks') return placeRocks(c, ch, view, un, on);
    if (ch.type === 'add_tree_area' && Array.isArray(ch.points)) {
      const pts = ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1]));
      if (pts.length < 3 || pts.length > 80 || pts.length !== ch.points.length) throw new Wrong('points must be 3 to 80 [x, z] pairs');
      if (!pts.every((p) => on(p[0], p[1]))) throw new Wrong('part of that outline is off the course');
      const lo = clamp(+ch.height_min_m || 0, 2, 40), hi = clamp(+ch.height_max_m || 0, 2, 40);
      const item = { pts: pts.map((p) => [r2(p[0]), r2(p[1])]), density: ['sparse', 'medium', 'dense'].includes(ch.density) ? ch.density : 'medium', ...(kind ? { kind } : {}), ...(ch.height_max_m > 0 ? { hMin: Math.min(lo, hi), hMax: Math.max(lo, hi) } : {}) };
      (real.treeAreas ||= []).push(item);
      Object.assign(un, { list: 'treeAreas', item });
      return `a ${pts.length}-point stand of ${kind || 'the game\'s choice of'} trees`;
    }
    let p = fin(ch.x) && fin(ch.z) ? { x: ch.x, z: ch.z } : null;
    if (!p && fin(ch.px) && fin(ch.py)) {
      if (!view) throw new Wrong('px and py need "view": the id of the view they are on');
      p = fromPx(view, ch.px, ch.py);
    }
    if (!p) throw new Wrong('needs x and z, or px and py with a view');
    if (!on(p.x, p.z)) throw new Wrong(`(${r1(p.x)}, ${r1(p.z)}) is off the course`);
    const at = `at (${r1(p.x)}, ${r1(p.z)})`;
    if (ch.type === 'set_building') {
      if (ch.building !== REMOVED && !BUILDINGS.includes(ch.building)) throw new Wrong(`building must be one of ${BUILDINGS.join(', ')}, or ${REMOVED}`);
      const b = built.buildings.find((q) => buildingTest([q], 0)(p.x, p.z))
        || built.buildings.map((q) => { const f = footprintInfo(q.pts); return { q, d: Math.hypot(f.cx - p.x, f.cz - p.z) }; }).filter((o) => o.d < 25).sort((a, b2) => a.d - b2.d)[0]?.q;
      if (!b) throw new Wrong(`no building within 25 m of (${r1(p.x)}, ${r1(p.z)})`);
      if (b.type === ch.building) throw new Wrong(`the building ${at} is a ${b.type} already`);
      const key = buildingKey(b);
      Object.assign(un, { building: key, was: real.buildingTypes?.[key] ?? null });
      (real.buildingTypes ||= {})[key] = ch.building;
      const was = b.type;
      b.type = ch.building;
      return ch.building === REMOVED ? `the ${was} ${at} taken out` : `the ${was} ${at} is now a ${ch.building}`;
    }
    if (ch.type === 'set_water') {
      if (!['pond', 'stream'].includes(ch.water)) throw new Wrong('water must be "pond" or "stream"');
      const list = waters(c);
      const hit = list.find(({ w }) => pointInPoly(w.pts, p.x, p.z))
        || list.map((o) => { const f = footprintInfo(o.w.pts); return { ...o, d: Math.hypot(f.cx - p.x, f.cz - p.z) }; }).filter((o) => o.d < 60).sort((a, b) => a.d - b.d)[0];
      if (!hit) throw new Wrong(`no water within 60 m of (${r1(p.x)}, ${r1(p.z)})`);
      const w = hit.w, flow = ch.water === 'stream', banks = flow && !!ch.banks;
      if (!!w.flow === flow && !!w.banks === banks) throw new Wrong(`the water ${at} is that already`);
      Object.assign(un, { water: hit.i, first: w.pts[0], flow: !!w.flow, banks: !!w.banks });
      if (flow) w.flow = true; else delete w.flow;
      if (banks) w.banks = true; else delete w.banks;
      return `the water ${at} is now a ${flow ? `stream${banks ? ' with banks' : ''}` : 'pond'}`;
    }
    // (the rest: checked as a photo's findings are - lib/photoref.js readAnswer - on a view of a metre a pixel)
    const area = { ...e, w: e.maxX - e.minX, h: e.maxZ - e.minZ };
    const type = { add_tree: 'tree', add_tree_area: 'tree_area' }[ch.type] || ch.type;
    const s = readAnswer({ findings: [{ type, x: p.x - e.minX, y: e.maxZ - p.z, size: ch.size, species: kind, radius_m: ch.radius_m, density: ch.density, height_min_m: ch.height_min_m, height_max_m: ch.height_max_m, sure: 'high' }] }, { id: '' }, area, c.grid, built).suggestions[0];
    if (!s) throw new Wrong({ tree: `a tree stands ${at} already, or a building does`, tree_area: `the ground ${at} is wooded or built on already`, remove_trees: `no trees ${at}` }[type] || `nothing to change ${at}`);
    if (type === 'tree') {
      const item = { x: r2(s.x), z: r2(s.z), size: s.size, ...(s.species ? { kind: s.species } : {}) };
      (real.userTrees ||= []).push(item);
      Object.assign(un, { list: 'userTrees', item });
      built.trees.push({ x: s.x, z: s.z, h: 13, r: 4 });
      return `a ${s.size} ${s.species || 'tree'} ${at}`;
    }
    if (type === 'tree_area') {
      const pts = Array.from({ length: 14 }, (_, i) => [r2(s.x + Math.cos((i / 14) * 2 * Math.PI) * s.r), r2(s.z + Math.sin((i / 14) * 2 * Math.PI) * s.r)]);
      const item = { pts, density: s.density, ...(s.species ? { kind: s.species } : {}), ...(s.hMin ? { hMin: s.hMin, hMax: s.hMax } : {}) };
      (real.treeAreas ||= []).push(item);
      Object.assign(un, { list: 'treeAreas', item });
      return `a ${s.density} stand of ${s.species || 'trees'} ${s.r * 2} m across ${at}`;
    }
    if (type === 'remove_trees') {
      const near = (x, z) => Math.hypot(x - s.x, z - s.z) <= s.r;
      const mineGone = (real.userTrees || []).filter((t) => near(t.x, t.z)), mine = mineGone.length;
      real.userTrees = (real.userTrees || []).filter((t) => !near(t.x, t.z));
      const gone = built.trees.filter((t) => near(t.x, t.z)), marks = gone.map((t) => [r2(t.x), r2(t.z)]);
      (real.removedTrees ||= []).push(...marks);
      Object.assign(un, { removed: marks, userTrees: mineGone });
      built.trees = built.trees.filter((t) => !near(t.x, t.z));
      const n = Math.max(gone.length, mine);
      return `${n} tree${n === 1 ? '' : 's'} taken out within ${s.r} m of (${r1(p.x)}, ${r1(p.z)})`;
    }
    const item = { pts: [[r2(s.x), r2(s.z)]], r: r2(s.r), ...(type === 'clear_tall_grass' ? { clear: true } : {}) };
    (real.tallGrass ||= []).push(item);
    Object.assign(un, { list: 'tallGrass', item });
    return `tall grass ${type === 'clear_tall_grass' ? 'cleared' : 'painted'} ${s.r * 2} m across ${at}`;
  }

  // Rocks laid on c.real.rocks as one group ({ pts: [[x, z, size across], ...], look? }): a boulder,
  // a pile, or a line of stones (rows deep). Stones inside a building are left out. The game lays
  // them as rocks added in its designer (the course editor's Save: trees_design.json)
  function placeRocks(c, ch, view, un, on) {
    const kind = ch.rocks || 'single';
    if (!['single', 'pile', 'line'].includes(kind)) throw new Wrong('rocks must be "single", "pile" or "line"');
    if (ch.rock_look !== undefined && !ROCK_LOOKS.includes(ch.rock_look)) throw new Wrong(`rock_look must be one of ${ROCK_LOOKS.join(', ')}`);
    const size = clamp(fin(+ch.rock_size_m) && +ch.rock_size_m > 0 ? +ch.rock_size_m : kind === 'line' ? 0.6 : 1.2, 0.3, 4);
    // (the same stones every time for the same change: a hash of where, not Math.random)
    let seed = 0;
    const rnd = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
    const stones = [];
    let x0, z0, said;
    if (kind === 'line') {
      const pts = Array.isArray(ch.points) ? ch.points.filter((p) => fin(p?.[0]) && fin(p?.[1])) : [];
      if (pts.length < 2 || pts.length > 40 || pts.length !== ch.points.length) throw new Wrong('a line of rocks needs points: 2 to 40 [x, z] pairs');
      if (!pts.every((p) => on(p[0], p[1]))) throw new Wrong('part of that line is off the course');
      seed = Math.abs(Math.round(pts[0][0] * 31 + pts[0][1] * 17)) >>> 0;
      const rows = clamp(Math.round(+ch.rows || 1), 1, 3), step = size * 0.95;
      let len = 0;
      for (let i = 1; i < pts.length; i++) {
        const [ax, az] = pts[i - 1], [bx, bz] = pts[i], d = Math.hypot(bx - ax, bz - az);
        if (d < 0.01) continue;
        const ux = (bx - ax) / d, uz = (bz - az) / d;
        for (let t = i === 1 ? 0 : step / 2; t <= d + 1e-6; t += step)
          for (let r = 0; r < rows; r++) {
            const off = (r - (rows - 1) / 2) * size * 0.85, along = t + (r % 2 ? step / 2 : 0);
            if (along > d + 1e-6) continue;
            stones.push([ax + ux * along - uz * off, az + uz * along + ux * off, size * (0.8 + 0.4 * rnd())]);
          }
        len += d;
      }
      x0 = pts.reduce((a, p) => a + p[0], 0) / pts.length; z0 = pts.reduce((a, p) => a + p[1], 0) / pts.length;
      said = `a ${rows > 1 ? `${rows}-deep ` : ''}line of ${stones.length} stones ${r1(len)} m long`;
    } else {
      let p = fin(ch.x) && fin(ch.z) ? { x: ch.x, z: ch.z } : null;
      if (!p && fin(ch.px) && fin(ch.py)) {
        if (!view) throw new Wrong('px and py need "view": the id of the view they are on');
        p = fromPx(view, ch.px, ch.py);
      }
      if (!p) throw new Wrong('needs x and z, or px and py with a view');
      if (!on(p.x, p.z)) throw new Wrong(`(${r1(p.x)}, ${r1(p.z)}) is off the course`);
      x0 = p.x; z0 = p.z;
      seed = Math.abs(Math.round(p.x * 31 + p.z * 17)) >>> 0;
      if (kind === 'single') { stones.push([p.x, p.z, size]); said = `a ${r1(size)} m boulder`; }
      else {
        const rad = clamp(+ch.radius_m || 3, 1, 20), n = clamp(Math.round(+ch.count || Math.min(60, Math.round((rad * rad) / (size * size)) + 3)), 2, MAX_ROCKS);
        for (let i = 0; i < n; i++) {
          // (spread over the circle, a little closer in the middle)
          const a = rnd() * 2 * Math.PI, d = rad * Math.sqrt(rnd()) * 0.95;
          stones.push([p.x + Math.cos(a) * d, p.z + Math.sin(a) * d, size * (0.6 + 0.8 * rnd())]);
        }
        said = `a pile of ${n} stones ${r1(rad * 2)} m across`;
      }
    }
    const built = c.built(), inside = buildingTest(built.buildings, 0.5);
    const kept = stones.filter(([x, z]) => on(x, z) && !inside(x, z)).slice(0, MAX_ROCKS).map(([x, z, sz]) => [r2(x), r2(z), r2(clamp(sz, 0.3, 4))]);
    if (!kept.length) throw new Wrong(`no room for rocks at (${r1(x0)}, ${r1(z0)}): off the course or in a building`);
    const look = ch.rock_look && ch.rock_look !== 'game' ? ch.rock_look : '';
    const item = { pts: kept, ...(look ? { look } : {}) };
    (c.real.rocks ||= []).push(item);
    Object.assign(un, { list: 'rocks', item });
    return `${said}${look ? ` (${look})` : ''} at (${r1(x0)}, ${r1(z0)})${kept.length < stones.length ? `, ${stones.length - kept.length} left out (in a building or off the course)` : ''}`;
  }

  // The course's look changed on c.data: what changed (sentences)
  function look(c, l) {
    const out = [], d = c.data;
    if (l.green_speed !== undefined) {
      if (!fin(l.green_speed) || l.green_speed < 6 || l.green_speed > 15) throw new Wrong('green_speed must be 6 to 15');
      d.DefaultStimp = r1(l.green_speed); out.push(`green speed ${d.DefaultStimp}`);
    }
    const grass = courseGrass(d);
    for (const [key, kind, name] of [['rough_height_cm', 'rough', 'rough'], ['tall_grass_height_cm', 'native', 'tall grass']]) {
      if (l[key] === undefined) continue;
      if (!fin(l[key])) throw new Wrong(`${key} must be a number`);
      const R = GRASS_RANGE[kind], sc = r2(clamp(l[key] / R.cm, R.min, R.max));
      grass[`${kind}Scale`] = sc; grass[kind] = nearestGrass(kind, sc);
      d.Grass = { rough: grass.rough, native: grass.native, roughScale: grass.roughScale, nativeScale: grass.nativeScale };
      out.push(`${name} about ${grassCm(kind, sc)} cm`);
    }
    for (const part of ['fairway', 'green']) {
      const v = l[`${part}_mowing`];
      if (v === undefined) continue;
      if (!MOWS.includes(v)) throw new Wrong(`${part}_mowing must be one of ${MOWS.join(', ')}`);
      d.Mowing = { ...courseMowing(d), [part]: v }; out.push(`${part}s mown ${v}`);
    }
    const surface = courseSurface(d);
    let coloured = false;
    for (const part of ['fairway', 'green', 'rough']) {
      const v = l[`${part}_colours`];
      if (v === undefined) continue;
      if (!['game', 'photo'].includes(v)) throw new Wrong(`${part}_colours must be "game" or "photo"`);
      surface[part] = v; coloured = true; out.push(`${part} colours from the ${v === 'photo' ? 'aerial photo' : 'game'}`);
    }
    if (coloured) { const sd = surfaceData(surface); if (sd) d.Surface = sd; else delete d.Surface; }
    if (l.trees_off !== undefined) {
      const ids = TREE_SPECIES.map((s) => s.id);
      if (!Array.isArray(l.trees_off) || !l.trees_off.every((t) => ids.includes(t))) throw new Wrong('trees_off must be a list of tree species ids');
      if (l.trees_off.length >= ids.length) throw new Wrong('trees_off can\'t turn every species off');
      if (l.trees_off.length) d.TreesOff = [...new Set(l.trees_off)]; else delete d.TreesOff;
      out.push(l.trees_off.length ? `no ${l.trees_off.join(', ')}` : 'every tree species allowed');
    }
    return out;
  }

  // ---------------------------------------------------------------- each tool: (args, who) -> text, or { text, images }

  const run = {
    list_courses() {
      let dirs = [];
      try { dirs = fs.readdirSync(coursesDir, { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name); } catch { /* none */ }
      const list = dirs.filter(fileOf).map((id) => {
        try { const d = readJson(fileOf(id)); return { id, name: d.CourseName || id, location: d.Location || '', holes: (d.Holes || []).length }; } catch { return null; }
      }).filter(Boolean);
      return JSON.stringify({ courses: list }, null, 1);
    },
    get_course({ course: id }) {
      const c = open(id), e = extentOf(c.grid), d = c.data, built = c.built(), grass = courseGrass(d);
      const count = (list, key) => list.reduce((o, v) => { o[v[key]] = (o[v[key]] || 0) + 1; return o; }, {});
      return JSON.stringify({
        id, name: c.info.name, location: c.info.location, latitude: c.info.lat, longitude: c.info.lon,
        space: 'x east, z north, metres', extent: Object.fromEntries(Object.entries(e).map(([k, v]) => [k, Math.round(v)])),
        holes: c.holes.map((h) => ({ hole: h.number, par: h.par, tee: { x: r1(h.tee.x), z: r1(h.tee.z) }, green: { x: r1(h.green.x), z: r1(h.green.z) }, length_m: Math.round(Math.hypot(h.tee.x - h.green.x, h.tee.z - h.green.z)) })),
        look: {
          green_speed: d.DefaultStimp || 10, rough_height_cm: grassCm('rough', grass.roughScale), tall_grass_height_cm: grassCm('native', grass.nativeScale),
          mowing: courseMowing(d), colours: courseSurface(d), trees_off: d.TreesOff || [],
        },
        trees: { total: built.trees.length, added_singly: (c.real.userTrees || []).length, stands_added: (c.real.treeAreas || []).length, taken_out: (c.real.removedTrees || []).length },
        rocks_added: (c.real.rocks || []).map((g) => ({ stones: g.pts.length, at: [r1(g.pts.reduce((a, p) => a + p[0], 0) / g.pts.length), r1(g.pts.reduce((a, p) => a + p[1], 0) / g.pts.length)], ...(g.look ? { look: g.look } : {}) })),
        tall_grass_strokes: (c.real.tallGrass || []).length,
        buildings: { count: built.buildings.length, by_type: count(built.buildings, 'type'), list: built.buildings.slice(0, 80).map((b) => { const f = footprintInfo(b.pts); return { type: b.type, x: r1(f.cx), z: r1(f.cz) }; }) },
        water: waters(c).slice(0, 80).map(({ w }) => { const f = footprintInfo(w.pts); return { kind: w.flow ? 'stream' : 'pond', ...(w.banks ? { banks: true } : {}), x: r1(f.cx), z: r1(f.cz) }; }),
        shapes: Object.fromEntries(Object.entries(c.real.features || {}).map(([k, v]) => [k, v.length])),
        reference_photos: readRefs(c.sat).photos.length,
        change_sets: readStore(c).sets.filter((s) => !s.undone).length, changes_waiting_for_the_player: readStore(c).pending.length,
        the_game_has: { tree_species: Object.fromEntries([...TREE_MIXES.filter((m) => m.id !== 'auto'), ...TREE_SPECIES].map((s) => [s.id, s.label + (s.about ? `: ${s.about}` : '')])), building_types: BUILDINGS },
      }, null, 1);
    },
    async view_course_area(a) {
      const c = open(a.course), area = viewArea(c, a), layer = ['built', 'both'].includes(a.layer) ? a.layer : 'aerial';
      const built = layer === 'aerial' ? { buildings: [], trees: [] } : c.built();
      let pics;
      try { pics = await aerial(area, c.geo, { pos: null }, built); } catch (err) { throw new Wrong(`The aerial photo couldn't be fetched (${err.message}): try again`); }
      const mpp = (area.maxX - area.minX) / area.w, inView = (p) => p.x >= area.minX && p.x <= area.maxX && p.z >= area.minZ && p.z <= area.maxZ;
      const px = (p) => { const [u, v] = toPx(area, p.x, p.z); return `(${u}, ${v})`; };
      const lines = [
        `view: ${viewId(area)}`,
        `${area.w} x ${area.h} pixels, north up, ${r4(mpp)} m a pixel: ${Math.round(area.maxX - area.minX)} m across.`,
        `A pixel (px, py) is x = ${area.minX} + px * ${r4(mpp)}, z = ${area.maxZ} - py * ${r4(mpp)}. Or pass view and px, py to edit_course.`,
        ...c.holes.filter((h) => inView(h.tee) || inView(h.green)).map((h) => `Hole ${h.number} (par ${h.par}): ${inView(h.tee) ? `tee at pixel ${px(h.tee)}` : 'tee out of view'}, ${inView(h.green) ? `green at pixel ${px(h.green)}` : 'green out of view'}`),
      ];
      if (layer !== 'aerial') {
        const bs = built.buildings.map((b) => ({ ...footprintInfo(b.pts), type: b.type })).filter((b) => inView({ x: b.cx, z: b.cz }));
        lines.push(`The simulator has ${built.trees.filter(inView).length} trees here (green circles)${bs.length ? ` and these buildings (orange): ${bs.slice(0, 30).map((b) => `${b.type} at pixel ${px({ x: b.cx, z: b.cz })}`).join('; ')}` : ' and no buildings'}.`);
      }
      return { text: lines.join('\n'), images: [...(layer !== 'built' ? [image(pics.aerial)] : []), ...(layer !== 'aerial' ? [image(pics.map)] : [])] };
    },
    list_reference_photos({ course: id }) {
      const c = open(id), s = refsState(c.sat);
      return JSON.stringify({
        photos: s.photos.map((p) => ({ id: p.id, caption: p.caption, hole: p.hole, taken_at: p.pos, facing_deg: p.heading, placed_by: p.posFrom, from: p.page || p.source, credit: p.credit, size: `${p.w}x${p.h}`, ...(p.summary ? { seen_before: p.summary } : {}) })),
        search: s.job.state === 'run' ? s.job.message : 'not running',
      }, null, 1);
    },
    view_reference_photo({ course: id, photo }) {
      const c = open(id), p = readRefs(c.sat).photos.find((q) => q.id === photo);
      if (!p) throw new Wrong('No such photo: list_reference_photos gives the ids');
      const sent = forSending(fs.readFileSync(refFile(c.sat, p.file)));
      const where = p.pos ? `Taken at (${p.pos.x}, ${p.pos.z})${fin(p.heading) ? `, facing ${p.heading} degrees from north` : ''} (placed by ${p.posFrom}).` : 'Where it was taken is not known: place_reference_photo records it once you have worked it out.';
      return { text: [p.caption && `Caption: ${p.caption}`, p.hole ? `Hole ${p.hole}.` : 'Hole not known.', where, p.page && `From ${p.page}`, p.credit && `Credit: ${p.credit}`].filter(Boolean).join('\n'), images: [image(sent.data, sent.type)] };
    },
    async find_reference_photos({ course: id }) {
      const c = open(id), before = readRefs(c.sat).photos.length;
      const r = findPhotos(c.sat, c.info, c.ctx, (m) => log(`${id}: ${m}`));
      if (r.error) throw new Wrong(r.error);
      const done = await Promise.race([refsJob(c.sat), new Promise((res) => setTimeout(() => res(null), 110000))]);
      const now = readRefs(c.sat).photos.length;
      return done ? `${now - before} new photos (${now} in all). ${refsState(c.sat).job.message}.` : `Still looking after two minutes: ${now - before} new photos so far. list_reference_photos shows when it's done.`;
    },
    async add_reference_photo(a) {
      const c = open(a.course);
      const buf = await (download || fetchPicture)(String(a.url || ''));
      const r = addPhoto(c.sat, buf, { source: 'assistant', url: a.url, page: /^https?:\/\//.test(a.page || '') ? a.page : a.url, caption: a.caption, credit: a.credit, ...(Number.isInteger(a.hole) ? { hole: a.hole } : {}) }, c.ctx);
      if (r.error) throw new Wrong(r.error);
      return `${r.already ? 'That picture was kept already' : 'Kept'}: photo ${r.photo.id}, ${r.photo.w}x${r.photo.h}${r.photo.hole ? `, hole ${r.photo.hole}` : ''}.`;
    },
    place_reference_photo(a) {
      const c = open(a.course);
      const r = updatePhoto(c.sat, a.photo, { ...(fin(a.x) && fin(a.z) ? { pos: { x: a.x, z: a.z } } : {}), ...(fin(a.heading) ? { heading: a.heading } : {}), ...(Number.isInteger(a.hole) ? { hole: a.hole } : {}) }, c.ctx);
      if (r.error) throw new Wrong(r.error);
      return JSON.stringify({ id: r.photo.id, hole: r.photo.hole, taken_at: r.photo.pos, facing_deg: r.photo.heading });
    },
    edit_course(a, who) {
      const c = open(a.course), changes = Array.isArray(a.changes) ? a.changes : [], l = a.look && typeof a.look === 'object' ? a.look : null;
      if (!changes.length && !l) throw new Wrong('Nothing to do: give changes, look, or both');
      if (changes.length > MAX_CHANGES) throw new Wrong(`${MAX_CHANGES} changes at most in one call`);
      const view = a.view ? viewFromId(a.view) : null;
      if (a.view && !view) throw new Wrong('That isn\'t a view id: view_course_area gives one');
      const left = (skipped) => (skipped.length ? ['Left out:', ...skipped] : []);
      if (a.mode === 'suggest' || readStore(c).approve) {
        const r = suggest(c, { changes, look: l, view, by: who, note: a.note });
        if (!r.done.length) return `Nothing to suggest.\n${left(r.skipped).join('\n')}`;
        return [`${r.done.length} changes wait for the player to approve in the course editor (its AI assistant panel). Nothing on the course has changed yet${a.mode === 'suggest' ? '' : ': the player has asked to approve each change first'}.`, ...r.done, ...left(r.skipped)].join('\n');
      }
      const r = makeSet(c, { changes, look: l, view, by: who, note: a.note });
      if (!r.set) return `Nothing changed.\n${left(r.skipped).join('\n')}`;
      return [`Change set ${r.set.id}: ${r.set.made} made${r.skipped.length ? `, ${r.skipped.length} left out` : ''}. undo_changes takes it back.`, ...(r.looked.length ? [`Look: ${r.looked.join('; ')}.`] : []), ...r.done, ...left(r.skipped)].join('\n');
    },
    list_changes({ course: id }) {
      const st = readStore(open(id));
      const said = (ch) => `${ch.text}${ch.removed ? ' (the player took this out)' : ch.kept ? ' (the player kept this)' : ''}`;
      return JSON.stringify({ change_sets: st.sets.map(({ changes, lookWas, ...s }) => ({ ...s, changes: (changes || []).map(said) })), waiting_for_the_player: st.pending.map((p) => p.text) }, null, 1);
    },
    undo_changes({ course: id, id: setId }) {
      const r = undo(open(id), setId);
      return `Taken back: ${r.back.map((s) => `${s.id} (${s.note || 'no note'})`).join(', ')}. The course is as it was before ${r.to}.`;
    },
    log_cannot_build({ course: id, items }, who) {
      const c = open(id), n = addWishes(c.sat, items, who || 'an assistant');
      return `${n} added to the wish list${Array.isArray(items) && n < items.length ? ` (${items.length - n} were there already, or empty)` : ''}. get_wish_list writes it out for the player.`;
    },
    get_wish_list({ course: id }) {
      const c = open(id), w = wishlistText(c.sat, c.info, version);
      return w.count ? w.parts.join('\n\n--- next message ---\n\n') : 'The wish list is empty.';
    },
    put_course_in_game({ course: id }) {
      open(id);
      const r = exportToGame(id);
      if (r?.error) throw new Wrong(r.error);
      return 'Started. It takes several minutes: game_export_status says how it is going.';
    },
    game_export_status() { return JSON.stringify(exportState()); },
  };
  const tools = [...TOOLS, ...(exportToGame && exportState ? GAME_TOOLS : [])];
  const listed = tools.map(({ read, destructive, open: world, ...t }) => ({ ...t, annotations: { title: t.title, readOnlyHint: !!read, destructiveHint: !!destructive, openWorldHint: !!world } }));

  // A tool called: the MCP result ({ content, isError? })
  async function call(name, args, who) {
    if (!tools.some((t) => t.name === name)) return null;
    try {
      const r = await run[name](args && typeof args === 'object' ? args : {}, who);
      return typeof r === 'string' ? { content: [{ type: 'text', text: r }] } : { content: [{ type: 'text', text: r.text }, ...r.images] };
    } catch (err) {
      if (!(err instanceof Wrong)) log(`${name}: ${err.stack || err.message}`);
      return { content: [{ type: 'text', text: err instanceof Wrong ? err.message : `That failed: ${err.message}` }], isError: true };
    }
  }

  // One JSON-RPC message in: the reply, or null when it wants none (a notification, a reply of the
  // client's). session: an object that lasts as long as the connection, where there is one.
  async function handle(msg, session = {}) {
    if (!msg || typeof msg !== 'object' || Array.isArray(msg) || msg.jsonrpc !== '2.0') return { jsonrpc: '2.0', id: null, error: { code: -32600, message: 'Not a JSON-RPC 2.0 message' } };
    if (typeof msg.method !== 'string' || msg.id === undefined || msg.id === null) return null;
    const ok = (result) => ({ jsonrpc: '2.0', id: msg.id, result }), bad = (code, message, data) => ({ jsonrpc: '2.0', id: msg.id, error: { code, message, ...(data ? { data } : {}) } });
    const p = msg.params && typeof msg.params === 'object' ? msg.params : {};
    // (a revision with no handshake names itself on every request)
    const asked = p._meta?.['io.modelcontextprotocol/protocolVersion'];
    if (asked && !MCP_VERSIONS.includes(asked)) return bad(-32022, 'Unsupported protocol version', { supported: MCP_VERSIONS, requested: asked });
    switch (msg.method) {
      case 'initialize':
        if (p.clientInfo?.name) session.client = String(p.clientInfo.name).slice(0, 60);
        return ok({ protocolVersion: MCP_VERSIONS.includes(p.protocolVersion) ? p.protocolVersion : MCP_VERSIONS[0], capabilities: { tools: { listChanged: false } }, serverInfo: { name: 'openteegolf-courses', title: 'Big Splash Golf courses', version: version || '0' }, instructions: INSTRUCTIONS });
      case 'ping': return ok({});
      case 'tools/list': return ok({ tools: listed });
      case 'tools/call': {
        if (typeof p.name !== 'string') return bad(-32602, 'Missing tool name');
        const r = await call(p.name, p.arguments, session.client);
        return r ? ok(r) : bad(-32602, `Unknown tool: ${p.name}`);
      }
      default: return bad(-32601, `Method not found: ${msg.method}`);
    }
  }
  return { handle, call, tools: listed, editors };
}

// ------------------------------------------------------------------ a picture from the web

// Addresses on this computer or its own network are never fetched for an assistant
const privateHost = (h) => {
  const host = h.replace(/^\[|\]$/g, '').toLowerCase();
  if (host === 'localhost' || host.endsWith('.localhost') || host.endsWith('.local') || host.endsWith('.internal')) return true;
  if (net.isIPv4(host)) { const [a, b] = host.split('.').map(Number); return a === 10 || a === 127 || a === 0 || (a === 169 && b === 254) || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168) || a >= 224; }
  if (net.isIPv6(host)) return host === '::1' || host === '::' || /^(fc|fd|fe8|fe9|fea|feb|::ffff:)/.test(host);
  return false;
};
export async function fetchPicture(address) {
  let url = address;
  for (let hop = 0; hop < 4; hop++) {
    let u;
    try { u = new URL(url); } catch { throw new Wrong('That isn\'t a web address'); }
    if (u.protocol !== 'https:' && u.protocol !== 'http:') throw new Wrong('Only http and https addresses');
    // (nor a name that resolves to one)
    const ips = net.isIP(u.hostname.replace(/^\[|\]$/g, '')) ? [] : await dns.lookup(u.hostname, { all: true }).catch(() => []);
    if (privateHost(u.hostname) || ips.some((a) => privateHost(a.address))) throw new Wrong('That address is on this computer or its network: only pictures on the web');
    let res;
    try { res = await fetch(u, { redirect: 'manual', headers: { 'User-Agent': 'Big Splash Golf (open-source golf simulator)', Accept: 'image/jpeg,image/png' }, signal: AbortSignal.timeout(30000) }); } catch (err) { throw new Wrong(`The picture couldn't be fetched (${err.message})`); }
    if (res.status >= 300 && res.status < 400 && res.headers.get('location')) { url = new URL(res.headers.get('location'), u).href; continue; }
    if (!res.ok) throw new Wrong(`The picture couldn't be fetched (HTTP ${res.status})`);
    if (+res.headers.get('content-length') > 12e6) throw new Wrong('That picture is too large (12 MB at most)');
    const buf = Buffer.from(await res.arrayBuffer());
    if (buf.length > 12e6) throw new Wrong('That picture is too large (12 MB at most)');
    return buf;
  }
  throw new Wrong('Too many redirects');
}

// ------------------------------------------------------------------ over HTTP

// POST /mcp on the helper. From this computer only: the helper listens on the whole network for
// the game on another PC, and these tools change courses.
const LOCAL = new Set(['127.0.0.1', '::1', '::ffff:127.0.0.1']);
const localName = (h) => /^(localhost|127\.0\.0\.1|\[::1\])(:\d+)?$/i.test(h || '');
export async function serveMcp(mcp, req, res, readBody) {
  const send = (code, body, headers = {}) => { res.writeHead(code, body === undefined ? headers : { 'Content-Type': 'application/json', ...headers }); res.end(body === undefined ? undefined : JSON.stringify(body)); };
  const refuse = (code, message) => send(code, { jsonrpc: '2.0', id: null, error: { code: -32600, message } });
  if (!LOCAL.has(req.socket.remoteAddress) || !localName(req.headers.host)) return refuse(403, 'Only from this computer');
  const origin = req.headers.origin;
  if (origin) { let h = ''; try { h = new URL(origin).host; } catch { /* not one */ } if (!localName(h)) return refuse(403, 'Only from this computer'); }
  if (req.method !== 'POST') return send(405, undefined, { Allow: 'POST' });
  const v = req.headers['mcp-protocol-version'];
  if (v && !MCP_VERSIONS.includes(v)) return send(400, { jsonrpc: '2.0', id: null, error: { code: -32022, message: 'Unsupported protocol version', data: { supported: MCP_VERSIONS, requested: v } } });
  let msg;
  try { msg = await readBody(req, 2e6); } catch { return send(400, { jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }); }
  // (no sessions: the client's name, for the change sets' "by", rides on its user agent)
  const reply = await mcp.handle(msg, { client: String(req.headers['user-agent'] || '').split(/[\s/]/)[0].slice(0, 60) });
  return reply ? send(200, reply) : send(202);
}
