import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { airports } from '../scripts/lib/airports.js';
import { isNaviairPdfUrl } from '../scripts/lib/chart-policy.js';
import { extractAltitudes, extractStarts } from '../scripts/approach-starts.mjs';
import { buildReference, classifyChart, validateRefresh } from '../scripts/generate-data.mjs';

const json = async path => JSON.parse(await readFile(new URL(path, import.meta.url), 'utf8'));
const snapshot = await json('../data/charts.snapshot.json');
const reference = await json('../data/reference.json');
const runways = await json('../scripts/lib/runway-data.json');
const ground = await json('../scripts/lib/taxiway-data.json');

test('packaged data reproduces offline from source snapshots', () => {
  assert.deepEqual(buildReference(runways, ground, snapshot, reference.generatedAt), reference);
  assert.equal(reference.schema, 1);
  assert.ok(Number.isFinite(Date.parse(reference.generatedAt)));
  assert.equal(reference.airports.length, airports.length);
});

test('every airport preserves measured runways, geometry and dated public provenance', () => {
  assert.equal(reference.airports.find(airport => airport.id === 'EKSB').name, 'Sonderborg');
  for (const airport of reference.airports) {
    assert.deepEqual(airport.runways.map(value => value.id), airports.find(value => value.id === airport.id).runways);
    assert.deepEqual(airport.ground, ground[airport.id]);
    assert.ok(isNaviairPdfUrl(airport.source.url));
    assert.ok(airport.source.publisher);
    assert.ok(Number.isFinite(Date.parse(airport.source.retrieved)));
    assert.ok(Number.isFinite(Date.parse(airport.source.effective)));
    assert.equal(new URL(airport.ground.source.url).protocol, 'https:');
    assert.ok(Number.isFinite(Date.parse(airport.ground.source.retrieved)));
    for (const runway of airport.runways) {
      const source = runways[airport.id].thresholds.find(value => value.runway === runway.id);
      for (const key of ['length', 'width', 'surface', 'magneticBearing']) assert.equal(runway[key], source[key]);
    }
  }
});

test('approach fixes stay with the reviewed procedure, variant and category', () => {
  assert.ok(Number.isFinite(Date.parse(snapshot.startsRetrieved)));
  for (const airport of reference.airports) {
    for (const chart of airport.charts) {
      if (!chart.runway || !/ [-\u2013] [123]/.test(chart.title)) continue;
      const family = chart.title.replace(/ [-–] [123]/, ' - 2');
      const source = snapshot.airports[airport.id].find(entry => entry.title.replace(/^\d+\.\s*/, '').replace(' – ', ' - ') === family);
      assert.ok(source?.starts?.length, chart.title);
      assert.deepEqual(chart.starts, source.starts);
    }
  }
  const ils = reference.airports[0].charts.find(chart => chart.title.includes('ILS or LOC RWY 22L - 1'));
  assert.deepEqual(ils.starts.map(fix => fix.name), ['VOCXI', 'ODLAQ', 'EXTAR', 'CH610']);
  const charts = reference.airports.find(airport => airport.id === 'EKRK').charts;
  const names = category => charts.find(chart => chart.title === `RNAV (GNSS) RWY 11 - 1 (ACFT CAT ${category})`).starts.map(start => start.name);
  assert.deepEqual(names('A+B'), ['RK365', 'RK364', 'RK363', 'RK366']);
  assert.deepEqual(names('C+D'), ['RK365', 'RK364', 'RK366']);
  const missing = structuredClone(snapshot);
  delete missing.airports.EKRK.find(chart => chart.title.endsWith('11 - 2 (ACFT CAT A+B)')).starts;
  const rebuilt = buildReference(runways, ground, missing).airports.find(airport => airport.id === 'EKRK');
  assert.ok(rebuilt.charts.filter(chart => chart.type === 'RNP' && chart.title.endsWith('(ACFT CAT A+B)')).every(chart => !chart.starts));
});

test('PDF rows use explicit IAF roles and spatially aligned DMS coordinates', () => {
  const item = (str, left, top) => ({ str, transform: [1, 0, 0, 1, left, top] });
  const items = [item('EKCH RNP RWY 04L waypoint coordinates', 0, 80), item('55 30 58.35N 012 18 41.73E', 80, 51),
    item('IF', 0, 30), item('CH710 (IF) 55 27 48.61N 012 25 05.31E', 210, 50), item('IAF / IF', 40, 50), item('ZAQQI', 0, 50)];
  const title = 'EKCH RNP RWY 04L - 2';
  assert.deepEqual(extractStarts(items, 'EKCH', title), [{ role: 'IAF/IF', name: 'ZAQQI', lat: 55.5162083, lon: 12.3115917 },
    { role: 'IF', name: 'CH710', lat: 55.4635028, lon: 12.4181417 }]);
  assert.throws(() => extractStarts(items, 'EKCH', 'EKCH RNP RWY 04R - 2'), /Unexpected procedure/);
  assert.throws(() => extractStarts(items.filter(item => !item.str.includes('58.35N')), 'EKCH', title), /Ambiguous IAF/);
});

test('leg tables supply start altitudes without reading missed approach legs', () => {
  const item = (str, left, top) => ({ str, transform: [1, 0, 0, 1, left, top] });
  const leg = (top, serial, path, fix, altitude) => [item(serial, 87, top), item(path, 126, top), item(fix, 158, top), item(altitude, 393, top)];
  const items = [item('Altitude (ft)', 386, 705), item('Speed', 434, 711), ...leg(687, '010', 'IF', 'GINUB', '+2100'),
    ...leg(669, '020', 'TF', 'MOMZE', '+2000'), ...leg(651, '010', 'IF', 'ALINI', '-'), ...leg(633, '020', 'TF', 'MOMZE', '@2000'),
    ...leg(615, '030', 'TF', 'RW10R', '-'), ...leg(597, '040', 'DF', 'GINUB', '+4000'), ...leg(579, '010', 'CF', 'MOMZE', '+3000')];
  assert.deepEqual([...extractAltitudes(items, ['GINUB', 'ALINI', 'MOMZE'], 'test')], [['GINUB', 2100], ['MOMZE', 2000]]);
  assert.throws(() => extractAltitudes([...items, ...leg(561, '010', 'IF', 'GINUB', '+2500')], ['GINUB'], 'test'), /Review altitude/);
});

test('every approach states the altitude it starts at', () => {
  const feet = value => Number.isInteger(value) && value >= 1500 && value <= 5000;
  for (const airport of reference.airports) {
    for (const chart of airport.charts.filter(entry => entry.runway && !['ADC', 'other'].includes(entry.type))) {
      const initial = (chart.starts ?? []).filter(fix => fix.role !== 'IF');
      assert.ok(initial.length || chart.startAlt, chart.title);
      for (const fix of initial) assert.ok(feet(fix.alt), `${chart.title} ${fix.name}`);
      if (chart.iafNote || chart.startNote) assert.ok(feet(chart.startAlt), chart.title);
    }
  }
  const altitudes = (id, title) => {
    const chart = reference.airports.find(a => a.id === id).charts.find(c => c.title === title);
    return Object.fromEntries(chart.starts.map(fix => [fix.name, fix.alt]));
  };
  assert.deepEqual(altitudes('EKAH', 'EKAH ILS RWY 10R'), { GINUB: 2100, RUDOV: 2300, ALINI: 2000, MOMZE: 2000 });
  // The ILS and RNP charts publish different altitudes at the same fixes.
  assert.deepEqual(altitudes('EKKA', 'EKKA ILS or LOC RWY 27L'), { GIROG: 2300, LIRGO: 2300, RIKSU: 2300 });
  assert.deepEqual(altitudes('EKKA', 'EKKA RNP RWY 27L - 1'), { LIRGO: 2000, GIROG: 2000, RIKSU: 2000 });
  assert.deepEqual(altitudes('EKRK', 'RNAV (GNSS) RWY 11 - 1 (ACFT CAT A+B)'), { RK365: 3000, RK364: 3000, RK363: 2000, RK366: undefined });
});

test('charts are published catalogue entries, never runway/procedure combinations', () => {
  assert.equal(snapshot.url, 'https://aim.naviair.dk/');
  assert.ok(Number.isFinite(Date.parse(snapshot.retrieved)));
  for (const airport of reference.airports) {
    assert.equal(airport.charts.length, snapshot.airports[airport.id].length);
    assert.ok(airport.charts.some(chart => chart.type === 'ADC'));
    for (const chart of airport.charts) {
      const published = snapshot.airports[airport.id].find(value => value.name === chart.name && value.url === chart.url);
      assert.ok(published);
      assert.equal(chart.title, published.title.replace(/^\d+\.\s*/, ''));
      assert.ok(isNaviairPdfUrl(chart.url));
      assert.ok(['ADC', 'other', 'ILS', 'RNP', 'VOR', 'NDB', 'LOC'].includes(chart.type));
      assert.ok(chart.runway === '' || airport.runways.some(runway => runway.id === chart.runway));
    }
  }
});

test('classification keeps LOC distinct and does not infer unavailable runways', () => {
  const chart = { title: 'EKBI LOC RWY 09', name: 'published.pdf', url: reference.airports[0].charts[0].url };
  assert.equal(classifyChart(chart, { id: 'EKBI', runways: ['09'] }).type, 'LOC');
  assert.equal(classifyChart(chart, { id: 'EKBI', runways: ['27'] }).runway, '');
  assert.equal(classifyChart({ ...chart, title: 'EKBI SID RWY 09 ILS' }, { id: 'EKBI', runways: ['09'] }).type, 'other');
  assert.throws(() => classifyChart({ ...chart, url: 'https://example.com/fake.pdf' }, airports[0]));
});

test('missing and suspiciously partial catalogues fail validation', () => {
  const incomplete = structuredClone(snapshot);
  incomplete.airports.EKCH = [];
  assert.throws(() => buildReference(runways, ground, incomplete), /Missing snapshot/);
  const partial = structuredClone(reference);
  partial.airports[0].charts = partial.airports[0].charts.filter(chart => chart.type === 'ADC');
  assert.throws(() => validateRefresh(partial, reference), /incomplete catalogue/);
});

test('standalone approach release includes valid charts for each supported airport', async () => {
  const data = await json('../data/approaches.json');
  assert.equal(data.schema, 1);
  assert.match(data.effective, /^\d{14}$/);
  const iso = data.effective.replace(/^(....)(..)(..)(..)(..)(..)$/, '$1-$2-$3T$4:$5:$6.000Z');
  assert.equal(new Date(iso).toISOString(), iso);
  for (const airport of airports) {
    const charts = data.airports[airport.id];
    assert.ok(Array.isArray(charts) && charts.length <= 256);
    assert.equal(new Set(charts.map(chart => chart.name)).size, charts.length);
    for (const chart of charts) {
      assert.ok(airport.runways.includes(chart.runway));
      assert.ok(['ILS', 'LOC', 'RNP', 'NDB', 'VOR'].includes(chart.type));
      assert.ok(typeof chart.title === 'string' && chart.title.length && typeof chart.name === 'string' && chart.name.length && chart.name.length < 256);
      assert.ok(isNaviairPdfUrl(chart.url));
      if (chart.starts === undefined) continue;
      assert.ok(Array.isArray(chart.starts) && chart.starts.length <= 32);
      for (const fix of chart.starts) {
        assert.match(fix.name, /^[A-Z0-9]{1,6}$/);
        assert.ok(Number.isFinite(fix.lat) && Math.abs(fix.lat) <= 90 && Number.isFinite(fix.lon) && Math.abs(fix.lon) <= 180);
      }
    }
  }
});

test('Karup ILS maps retain their own IAFs including the combined IAF/IF', () => {
  const airport = reference.airports.find(entry => entry.id === 'EKKA');
  const fixes = runway => airport.charts.find(chart => chart.type === 'ILS' && chart.runway === runway).starts;
  assert.deepEqual(fixes('09R'), [
    { role: 'IAF', name: 'BAMRU', lat: 56.3722806, lon: 8.7047333, alt: 2200 },
    { role: 'IAF', name: 'EBISO', lat: 56.2159444, lon: 8.7096389, alt: 2200 },
    { role: 'IAF/IF', name: 'REVBO', lat: 56.2952278, lon: 8.75825, alt: 2200 },
  ]);
  assert.deepEqual(fixes('27L').map(fix => fix.name), ['GIROG', 'LIRGO', 'RIKSU']);
});

test('standalone maps and transition-specific IFs keep their charted roles', () => {
  const chart = (id, title) => reference.airports.find(a => a.id === id).charts.find(c => c.title === title);
  const roles = c => c.starts.map(f => `${f.name}:${f.role}`);
  assert.deepEqual(roles(chart('EKAH', 'EKAH ILS RWY 10R')), ['GINUB:IAF', 'RUDOV:IAF', 'ALINI:IAF', 'MOMZE:IF']);
  assert.deepEqual(roles(chart('EKSB', 'EKSB ILS or LOC RWY 32')), ['LIBRI:IAF', 'SB322:IF']);
  assert.deepEqual(roles(chart('EKRK', 'RNAV (GNSS) RWY 03 - 1')).slice(3), ['RK376:IF', 'RK375:IF', 'RK374:IF']);
  assert.deepEqual(roles(chart('EKRK', 'RNAV (GNSS) RWY 29 - 1')).slice(3), ['RK292:IF']);
  assert.deepEqual(roles(chart('EKRK', 'NDB RWY 11 (ACFT CAT C+D)')), ['FISKO:IAF']);
  const aal = chart('EKYT', 'EKYT ILS or LOC RWY 08L');
  assert.equal(aal.iafNote, 'AAL R-260 / DME AE 5.2 NM');
  assert.equal(aal.starts, undefined);
  assert.equal(chart('EKRN', 'EKRN VOR RWY 11').starts, undefined);
});

test('routes, final fixes and localizers come from published sheets', () => {
  const near = (a, b) => Math.hypot((a.lat - b.lat) * 60, (a.lon - b.lon) * 60 * Math.cos(a.lat * Math.PI / 180));
  let routes = 0;
  for (const airport of reference.airports) {
    for (const runway of airport.runways) {
      const source = runways[airport.id].thresholds.find(value => value.runway === runway.id);
      assert.ok(source && Math.abs(runway.lat - 56) < 2.5 && runway.lon > 7 && runway.lon < 15.5);
    }
    for (const chart of airport.charts) {
      const threshold = airport.runways.find(value => value.id === chart.runway);
      if (chart.type === 'ILS') {
        assert.match(chart.ils?.frequency ?? '', /^1[01]\d\.\d\d$/, chart.title);
        assert.match(chart.ils.identifier, /^[A-Z]{2,4}$/);
        assert.ok(Math.abs(Number(chart.ils.course) - threshold.magneticBearing) < 6, chart.title);
      }
      if (chart.faf) assert.ok(near(chart.faf, threshold) > 2 && near(chart.faf, threshold) < 12, `${chart.title} FAF`);
      if (!chart.legs) continue;
      routes += 1;
      for (const leg of chart.legs) {
        assert.ok(leg.length > 1);
        for (const fix of leg) assert.ok(near(fix, threshold) < 40, `${chart.title} ${fix.name}`);
      }
    }
  }
  assert.ok(routes > 80);
  const ils = reference.airports[0].charts.find(chart => chart.type === 'ILS' && chart.runway === '22L');
  assert.deepEqual(ils.ils, { frequency: '109.50', identifier: 'OXS', course: '216' });
});

test('shipped procedures only name supported airports, runways and approach types', async () => {
  const text = await readFile(new URL('../data/procedures.txt', import.meta.url), 'utf8');
  let scope = null;
  for (const line of text.split(/\r?\n/).map(value => value.trim())) {
    if (!line || line.startsWith('#')) continue;
    if (!line.startsWith('[')) { assert.ok(scope, `entry before a heading: ${line}`); assert.ok(line.length <= 600); continue; }
    assert.match(line, /^\[[^\]]+\]$/);
    const [id, ...rest] = line.slice(1, -1).split(/\s+/);
    scope = airports.find(airport => airport.id === id);
    assert.ok(scope, line);
    for (const word of rest) assert.ok(scope.runways.includes(word) || ['ILS', 'LOC', 'RNP', 'VOR', 'NDB', 'VIS'].includes(word), line);
  }
});
