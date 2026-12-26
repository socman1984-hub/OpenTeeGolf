// Every course built gets a folder of its own, whatever letters its name is in (lib/builder.js courseFolder).
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { courseFolder } from '../lib/builder.js';

let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };
const root = fs.mkdtempSync(path.join(os.tmpdir(), 'coursefolder-'));
const put = (folder, builder) => {
  fs.mkdirSync(path.join(root, folder), { recursive: true });
  fs.writeFileSync(path.join(root, folder, `${folder}.course.json`), JSON.stringify({ GolfSimBuilder: builder }));
};
const build = (name, id, tags = {}, type = 'way') => {
  const f = courseFolder(name, { type, id, tags }, root);
  put(f, { osmType: type, osmId: id });
  return f;
};
try {
  const a = build('남서울컨트리클럽', 11), b = build('안양컨트리클럽', 12), c = build('霞ヶ関カンツリー倶楽部', 13);
  check(new Set([a, b, c]).size === 3, `two Korean courses and a Japanese one: three folders (${a}, ${b}, ${c})`);
  check([a, b, c].every((f) => /^[\w-]+$/.test(f)), "folder names the helper's addresses take");
  check(build('남서울컨트리클럽', 11) === a && build('霞ヶ関カンツリー倶楽部', 13) === c, 'built again: the same folder');
  check(build('우정힐스', 14, { 'name:en': 'Woo Jeong Hills' }) === 'Woo_Jeong_Hills', 'the English name on the map is used');
  check(build('Pebble Beach Golf Links', 20) === 'Pebble_Beach_Golf_Links', 'a plain name is as it was');
  check(build('Riverside Golf Club', 21) === 'Riverside_Golf_Club' && build('Riverside Golf Club', 22) === 'Riverside_Golf_Club_22', 'two courses of one name: two folders');
  check(build('Riverside Golf Club', 22) === 'Riverside_Golf_Club_22', 'and the second one keeps its own');
  check(build('Riverside Golf Club', 21, {}, 'relation') !== 'Riverside_Golf_Club', "another kind of map shape with the same number isn't the same course");
  put('course', { osmType: 'way', osmId: 31 });
  check(build('가평베네스트', 31, { 'name:en': 'Gapyeong Benest' }) === 'course', "one built in 'course' before stays there");
  check(build('레이크사이드', 32) === 'course_32', 'and no other is built over it');
  put('Hand_Made', undefined);
  check(build('Hand Made', 33) === 'Hand_Made_33', "a course not from the map isn't built over");
  fs.writeFileSync(path.join(root, 'Hand_Made', 'Hand_Made.course.json'), '{broken');
  check(build('Hand Made', 34) === 'Hand_Made_34', "nor one that can't be read");
} finally { fs.rmSync(root, { recursive: true, force: true }); }
process.exit(failed ? 1 : 0);
