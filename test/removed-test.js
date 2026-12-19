// Buildings and roads taken out in the course editor stay out of the game.
import { keptBuildings, buildingKey } from '../public/js/buildingtypes.js';
import { keptRoads, roadKey } from '../public/js/roads.js';

let failed = 0;
const check = (ok, what) => { console.log(`${ok ? 'ok  ' : 'FAIL'} ${what}`); if (!ok) failed++; };

const box = (x, z) => ({ pts: [[x, z], [x + 10, z], [x + 10, z + 8], [x, z + 8]] });
const blds = [box(0, 0), box(-50.5, 20)];
check(keptBuildings(blds, { [buildingKey(blds[1])]: 'removed', [buildingKey(blds[0])]: 'barn' }).join() === [blds[0]].join(), 'a removed building is left out, a typed one kept');
check(keptBuildings(blds).length === 2 && keptBuildings(null).length === 0, 'nothing removed: all of them');

const roads = { yellowCentre: true, roads: [{ pts: [[0, 0], [5.5, -2.5], [10, 0]] }, { pts: [[0, 0], [10, 10]] }] };
check(roadKey(roads.roads[0]) === '0,0;6,-2;10,0', "a road's key rounds as the editor's does");
const kept = keptRoads(roads, [roadKey(roads.roads[0])]);
check(kept.roads.length === 1 && kept.roads[0] === roads.roads[1] && kept.yellowCentre, 'a removed road is left out');
check(keptRoads(null, ['x']) === null && keptRoads(roads, undefined) === roads, 'no roads, or none removed');
process.exit(failed ? 1 : 0);
