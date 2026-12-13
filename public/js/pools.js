// Swimming pools in the web game (lib/pools.js finds them: the map's and the aerial photo's). The
// ground here is one mesh that can't be dug, so each pool is drawn level on top of it: a stone
// coping round the edge, the water inside it a hand's width lower, and a skirt down to the ground
// where it slopes away. (The Unreal game digs a real basin: OTGPools.cpp.)
import * as THREE from 'three/webgpu';

const COPING = 0.45;   // m, the stone edge's width
const LIP = 0.06;      // m, the coping above the ground at the pool's highest point
const DROP = 0.08;     // m, the water below the coping

const W = (x, y, z) => [-x, y, z];   // (course space to the scene's: x east flipped, as buildings.js)

// A closed ring made anticlockwise (course space), without a repeated last point
function ccw(pts) {
  const p = pts.slice();
  if (p.length > 1 && p[0][0] === p[p.length - 1][0] && p[0][1] === p[p.length - 1][1]) p.pop();
  let a = 0;
  for (let i = 0, j = p.length - 1; i < p.length; j = i++) a += p[j][0] * p[i][1] - p[i][0] * p[j][1];
  return a < 0 ? p.reverse() : p;
}
// Each point moved out by d, along the bisector of its two edges (mitred, capped at 3 d)
function offset(p, d) {
  const n = p.length;
  return p.map((q, i) => {
    const a = p[(i - 1 + n) % n], b = p[(i + 1) % n];
    let e1x = q[0] - a[0], e1z = q[1] - a[1], e2x = b[0] - q[0], e2z = b[1] - q[1];
    const l1 = Math.hypot(e1x, e1z) || 1, l2 = Math.hypot(e2x, e2z) || 1;
    e1x /= l1; e1z /= l1; e2x /= l2; e2z /= l2;
    // (outward normals of an anticlockwise ring: the edge turned clockwise)
    const n1 = [e1z, -e1x], n2 = [e2z, -e2x];
    let mx = n1[0] + n2[0], mz = n1[1] + n2[1];
    const ml = Math.hypot(mx, mz) || 1;
    mx /= ml; mz /= ml;
    const k = Math.min(3, 1 / Math.max(0.2, mx * n1[0] + mz * n1[1]));
    return [q[0] + mx * d * k, q[1] + mz * d * k];
  });
}

// pools: [{ pts }]; heightAt(x, z). Returns { meshes, count }
export function buildPools(pools, heightAt) {
  const water = { pos: [], idx: [] }, stone = { pos: [], nrm: [], idx: [] };
  let count = 0;
  for (const pool of pools) {
    if (!pool.pts || pool.pts.length < 3) continue;
    const inner = ccw(pool.pts), outer = offset(inner, COPING);
    let top = -Infinity;
    for (const [x, z] of [...inner, ...outer]) { const h = heightAt(x, z); if (Number.isFinite(h)) top = Math.max(top, h); }
    if (!Number.isFinite(top)) continue;
    const level = top + LIP;
    count++;
    // The water: the pool's outline, triangulated
    const tris = THREE.ShapeUtils.triangulateShape(inner.map(([x, z]) => new THREE.Vector2(x, z)), []);
    const w0 = water.pos.length / 3;
    for (const [x, z] of inner) water.pos.push(...W(x, level - DROP, z));
    for (const [a, b, c] of tris) water.idx.push(w0 + a, w0 + c, w0 + b);
    // The coping (a flat ring), the inside wall down to the water, and the skirt down to the ground
    const n = inner.length;
    const quad = (p0, p1, p2, p3, nx, ny, nz) => {
      const s = stone.pos.length / 3;
      for (const p of [p0, p1, p2, p3]) { stone.pos.push(...p); stone.nrm.push(-nx, ny, nz); }
      stone.idx.push(s, s + 2, s + 1, s, s + 3, s + 2);
    };
    for (let i = 0; i < n; i++) {
      const j = (i + 1) % n, [ix, iz] = inner[i], [jx, jz] = inner[j], [ox, oz] = outer[i], [px, pz] = outer[j];
      quad(W(ix, level, iz), W(jx, level, jz), W(px, level, pz), W(ox, level, oz), 0, 1, 0);
      // (the inside wall faces into the pool: inward normal)
      const ex = jx - ix, ez = jz - iz, el = Math.hypot(ex, ez) || 1;
      quad(W(jx, level, jz), W(ix, level, iz), W(ix, level - DROP - 0.02, iz), W(jx, level - DROP - 0.02, jz), -ez / el, 0, ex / el);
      // (the skirt faces out, down to a little under the ground)
      const fx = px - ox, fz = pz - oz, fl = Math.hypot(fx, fz) || 1;
      const g0 = (heightAt(ox, oz) ?? level) - 0.1, g1 = (heightAt(px, pz) ?? level) - 0.1;
      quad(W(ox, level, oz), W(px, level, pz), W(px, g1, pz), W(ox, g0, oz), fz / fl, 0, -fx / fl);
    }
  }
  const meshes = [];
  if (count) {
    const wg = new THREE.BufferGeometry();
    wg.setAttribute('position', new THREE.Float32BufferAttribute(water.pos, 3));
    wg.setIndex(water.idx);
    wg.computeVertexNormals();
    const wm = new THREE.Mesh(wg, new THREE.MeshStandardMaterial({ color: 0x1a7d9e, roughness: 0.12, metalness: 0.05, emissive: 0x05303e, emissiveIntensity: 0.3, side: THREE.DoubleSide }));
    wm.name = 'PoolWater';
    const sg = new THREE.BufferGeometry();
    sg.setAttribute('position', new THREE.Float32BufferAttribute(stone.pos, 3));
    sg.setAttribute('normal', new THREE.Float32BufferAttribute(stone.nrm, 3));
    sg.setIndex(stone.idx);
    const sm = new THREE.Mesh(sg, new THREE.MeshStandardMaterial({ color: 0xd9d3c4, roughness: 0.85, side: THREE.DoubleSide }));
    sm.name = 'PoolCoping';
    sm.receiveShadow = wm.receiveShadow = true;
    sm.castShadow = true;
    meshes.push(wm, sm);
  }
  return { meshes, count };
}
