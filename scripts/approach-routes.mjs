import { extractAltitudes } from './approach-starts.mjs';

const decimal = (degrees, minutes, seconds) => Number((+degrees + minutes / 60 + seconds / 3600).toFixed(7));
const runwayFix = /^(?:RW\d{2}[LRC]?|MAPt)$/;

// The published path from each initial fix to the final approach fix, plus the
// FAF itself, read from a coding sheet. Missed approach legs are never read.
export function extractRoute(items, title) {
  const cells = items.map(item => ({ text: item.str.trim(), x: item.transform[4], y: item.transform[5] })).filter(cell => cell.text);
  const rows = [];
  for (const cell of [...cells].sort((a, b) => b.y - a.y)) {
    const row = rows.at(-1);
    if (row && Math.abs(row.y - cell.y) < 4) row.cells.push(cell);
    else rows.push({ y: cell.y, cells: [cell] });
  }
  for (const row of rows) row.cells.sort((a, b) => a.x - b.x);

  const points = new Map();
  let faf;
  const listed = [];
  let section;
  const coordinate = /\b([A-Z0-9]{4,6}|MAPt) (?:\(?((?:VOR|DME|IAF|IF|FAF|FAP|MAPt|MAHF|MATF|MATP)[^)\d]*(?:12)?)\)? )?(\d{2}) (\d{2}) (\d{2}\.\d+) ?N (\d{3}) (\d{2}) (\d{2}\.\d+) ?E\b/g;
  for (const row of rows) {
    const text = row.cells.map(cell => cell.text).join(' ').replace(/\s+/g, ' ');
    if (/^(?:RWY \d{2}[LRC]? )?from |^RNAV \d{2} via /i.test(text)) listed.push(section = []);
    for (const [, name, role = '', ...dms] of text.matchAll(coordinate)) {
      // Step-down fixes and thresholds share the runway's name; the threshold comes from the runway data.
      if (runwayFix.test(name) || /\bMAPt\b/.test(role)) { section = undefined; continue; }
      const point = { lat: decimal(...dms.slice(0, 3)), lon: decimal(...dms.slice(3)) };
      const prior = points.get(name);
      if (prior && (prior.lat !== point.lat || prior.lon !== point.lon)) throw new Error(`Conflicting ${name} in ${title}`);
      points.set(name, point);
      if (/\bFAF\b/.test(role)) {
        if (faf && faf !== name) throw new Error(`Two final approach fixes in ${title}`);
        faf = name;
      }
      // Some lists open with a navaid ahead of the initial fix.
      if (section && (section.length || /\bIAF\b/.test(role))) section.push(name);
    }
  }

  const legs = [];
  let open;
  let last = 0;
  for (const row of rows) {
    const serial = row.cells.find(cell => /^\d{3}$/.test(cell.text) && cell.x < 100);
    if (!serial) continue;
    const path = row.cells.find(cell => /^[A-Z]{2}$/.test(cell.text) && cell.x > serial.x && cell.x < serial.x + 60);
    const fix = path && row.cells.find(cell => cell.x > path.x && cell.x < path.x + 60 && /^(?:[A-Z0-9]{4,6}|MAPt)$/.test(cell.text));
    if (path?.text === 'IF') legs.push(open = []);
    // A missed approach restarts the serial without an IF leg.
    else if (+serial.text <= last) open = undefined;
    last = +serial.text;
    if (!open || !fix) continue;
    if (runwayFix.test(fix.text)) { open = undefined; continue; }
    open.push(fix.text);
    if (fix.text === faf) open = undefined;
  }
  legs.push(...listed);
  if (!faf || !legs.length) throw new Error(`Review route coverage for ${title}`);
  const joined = legs.filter(names => names.length > 1);
  for (const name of joined.flat()) if (!points.has(name)) throw new Error(`Missing coordinates for ${name} in ${title}`);
  if (!joined.some(names => names.at(-1) === faf)) throw new Error(`No leg reaches ${faf} in ${title}`);
  const alt = extractAltitudes(items, [faf], title).get(faf);
  return {
    faf: { name: faf, ...points.get(faf), ...(alt ? { alt } : {}) },
    legs: joined.map(names => names.map(name => ({ name, ...points.get(name) }))),
  };
}

export function validRoute({ faf, legs }) {
  const fix = value => /^[A-Z0-9]{4,6}$/.test(value.name) && Number.isFinite(value.lat) && Math.abs(value.lat) <= 90 && Number.isFinite(value.lon) && Math.abs(value.lon) <= 180;
  return fix(faf) && (faf.alt === undefined || (Number.isInteger(faf.alt) && faf.alt >= 500 && faf.alt <= 10000)) &&
    Array.isArray(legs) && legs.length > 0 && legs.length <= 16 && legs.every(leg => leg.length > 1 && leg.length <= 16 && leg.every(fix));
}

// Localizer frequency, identifier and course, only where every published sheet
// for the runway agrees. Uses the same reader as the website.
export async function refreshIls(snapshot, runwayOf) {
  const { resolveIlsReference } = await import('./lib/ils-service.js');
  for (const [airport, charts] of Object.entries(snapshot.airports)) {
    const groups = new Map();
    for (const chart of charts) {
      delete chart.ils;
      const runway = runwayOf(airport, chart);
      if (runway) groups.set(runway, [...(groups.get(runway) ?? []), chart]);
    }
    for (const [runway, group] of groups) {
      const { frequency, identifier, course, conflicts } = await resolveIlsReference(airport, runway, group);
      if (!frequency || !identifier || !course || conflicts.length) throw new Error(`Review ILS reference for ${airport} ${runway}`);
      for (const chart of group) chart.ils = { frequency, identifier, course };
    }
  }
  snapshot.ilsRetrieved = new Date().toISOString();
}
