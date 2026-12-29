import { createHash } from 'node:crypto';
import { extractRoute } from './approach-routes.mjs';
import { isNaviairPdfUrl } from './lib/chart-policy.js';

export function codingTitle(title) {
  return title.replace(/^\d+\.\s*/, '').replace(/ [-–] [123](?= |$)/, ' - 2');
}

function decimal(degrees, minutes, seconds) {
  if (+minutes >= 60 || +seconds >= 60) throw new Error('Invalid DMS coordinate');
  return Number((+degrees + minutes / 60 + seconds / 3600).toFixed(7));
}

export function isKarupMap(title) {
  return /^EKKA ILS or LOC RWY (09R|27L)$/.test(title);
}

function karupStarts(items, title) {
  const roles = items.filter(item => /^IAF(?:\s*\/\s*IF)?$/.test(item.str.trim()));
  const starts = [];
  for (const role of roles) {
    const below = (pattern, distance, tolerance) => items.filter(item => pattern.test(item.str.trim()) &&
      Math.abs(item.transform[4] - role.transform[4]) < 22 &&
      Math.abs(role.transform[5] - item.transform[5] - distance) < tolerance);
    const names = below(/^[A-Z]{5}$/, 8, 3);
    const latitudes = below(/^N\d{2} \d{2} \d{2}\.\d+$/, 16, 4);
    const longitudes = below(/^E\d{3} \d{2} \d{2}\.\d+$/, 25, 4);
    if (!latitudes.length && !longitudes.length) continue;
    if (names.length !== 1 || latitudes.length !== 1 || longitudes.length !== 1) throw new Error(`Ambiguous map IAF in ${title}`);
    const coordinate = item => decimal(...item.str.trim().slice(1).split(' '));
    starts.push({ role: role.str.includes('/') ? 'IAF/IF' : 'IAF', name: names[0].str.trim(), lat: coordinate(latitudes[0]), lon: coordinate(longitudes[0]) });
  }
  if (new Set(starts.map(start => start.name)).size !== 3 || starts.length !== 3) throw new Error(`Review map IAFs for ${title}`);
  return starts;
}

// Published altitude in feet at each named fix, from the leg tables on a coding
// sheet. "+3000" is at or above and "@2000" is at; "-" or blank prints none.
export function extractAltitudes(items, names, title) {
  const cells = items.map(item => ({ text: item.str.trim(), x: item.transform[4], y: item.transform[5] })).filter(cell => cell.text);
  const headers = cells.filter(cell => /^Altitude \(ft\)$/i.test(cell.text));
  const altitudes = new Map();
  let serial = Infinity, header, approach = false;
  for (const leg of cells.filter(cell => /^\d{3}$/.test(cell.text) && cell.x < 100).sort((a, b) => b.y - a.y)) {
    const above = headers.filter(cell => cell.y > leg.y).sort((a, b) => a.y - b.y)[0];
    if (!above) continue;
    const row = cells.filter(cell => Math.abs(cell.y - leg.y) < 4).sort((a, b) => a.x - b.x);
    const path = row.find(cell => /^[A-Z]{2}$/.test(cell.text) && cell.x > leg.x && cell.x < leg.x + 60);
    const fix = path && row.find(cell => cell.x > path.x && cell.x < path.x + 60 && /^[A-Z0-9]{2,6}$/.test(cell.text));
    // Each transition restarts the serial at an IF leg. Missed approaches never
    // begin with one, and follow the runway leg when they share a table.
    if (above !== header || +leg.text <= serial) approach = path?.text === 'IF';
    serial = +leg.text;
    header = above;
    if (fix && /^R?W\d{2}[LRC]?$/.test(fix.text)) approach = false;
    if (!approach || !fix || !names.includes(fix.text)) continue;
    const speed = cells.filter(cell => /^(?:Speed|\(kt\))$/.test(cell.text) && Math.abs(cell.y - above.y) < 15);
    if (!speed.length) throw new Error(`Unexpected leg table in ${title}`);
    const value = row.filter(cell => cell.x >= above.x - 6 && cell.x < Math.min(...speed.map(cell => cell.x)) - 1).map(cell => cell.text).join(' ');
    if (!value || value === '-') continue;
    const feet = Number(value.match(/^[+@]?(\d{3,5})$/)?.[1]);
    if (!feet || (altitudes.has(fix.text) && altitudes.get(fix.text) !== feet)) throw new Error(`Review altitude ${value} at ${fix.text} in ${title}`);
    altitudes.set(fix.text, feet);
  }
  return altitudes;
}

export function extractStarts(items, airport, title) {
  const text = items.map(item => item.str).join(' ').replace(/\s+/g, ' ').replace(/\s*\+\s*/g, '+');
  const [procedure, category = ''] = title.replace(`${airport} `, '').replace(/ \(CAT [I+ ]+\)$/, '').split(' - 2');
  const publishedCategory = text.match(/ \(ACFT CAT [A-Z]\+[A-Z]\)/)?.[0] ?? '';
  if (!text.includes(airport) || !text.includes(`${procedure} `) || category !== publishedCategory) {
    throw new Error(`Unexpected procedure in ${airport} ${title}`);
  }
  if (airport === 'EKKA' && isKarupMap(title)) return karupStarts(items, title);
  const fixes = new Map();
  // Match waypoint function columns, never the IF path descriptor in a leg table.
  const labels = items.filter(item => /\bI(?:A)?F\b/.test(item.str));
  for (const label of labels.sort((a, b) => b.transform[5] - a.transform[5])) {
    const row = items.filter(item => Math.abs(item.transform[5] - label.transform[5]) < 3)
      .sort((a, b) => a.transform[4] - b.transform[4])
      .map(item => item.str).join(' ').replace(/\s+/g, ' ');
    // Two coordinate columns may share a baseline; a transition can repeat a fix.
    const pattern = /\b([A-Z0-9]{5}) \(?(IAF|IF)(?:\s*\/\s*(IF|IAF|MAHF)| DME KOR 12| L RK)?\)? (\d{2}) (\d{2}) (\d{2}\.\d+)N (\d{3}) (\d{2}) (\d{2}\.\d+)E\b/g;
    const matches = [...row.matchAll(pattern)];
    if (/\bIAF\b|\(IF\b/.test(row.replace(pattern, ''))) throw new Error(`Ambiguous IAF/IF in ${title}: ${row}`);
    for (const match of matches) {
      const [, name, primary, secondary] = match;
      const role = secondary && secondary !== 'MAHF' ? 'IAF/IF' : primary;
      const fix = { role, name, lat: decimal(...match.slice(4, 7)), lon: decimal(...match.slice(7)) };
      const prior = fixes.get(name);
      if (prior && (prior.lat !== fix.lat || prior.lon !== fix.lon || prior.role !== role)) throw new Error(`Conflicting ${name} in ${title}`);
      fixes.set(name, fix);
    }
  }
  const starts = [...fixes.values()];
  if (!starts.some(f => f.role.includes('IAF')) || !starts.some(f => f.role.endsWith('IF'))) throw new Error(`Review IAF/IF coverage for ${title}`);
  for (const [name, alt] of extractAltitudes(items, starts.map(fix => fix.name), title)) fixes.get(name).alt = alt;
  return starts.sort((a, b) => Number(a.role === 'IF') - Number(b.role === 'IF'));
}

// Manually reviewed plan/profile labels. Require re-review if chart bytes change.
// Named positions are looked up only after the chart establishes the role.
// Numbers are the published altitudes in feet. `startNote` is where the chart
// begins the procedure when it labels no IAF.
const conventional = {
  'EKAH ILS RWY 10R': { hash: '146d617e25807223526c3262b1188c5af60fe285bc8c9683efd42699ec4eb6d3', iaf: { GINUB: 2100, RUDOV: 2300, ALINI: 2000 }, intermediate: { MOMZE: 2000 } },
  'EKAH ILS RWY 28L': { hash: '6b9adb665ca5eba7722cf34e53ea4220a417d67d027c3b8625285fb55b600583', iaf: { IBEKO: 2000, DESOM: 2100, BADUT: 2000 }, intermediate: { URUPA: 2000 } },
  'EKSB ILS or LOC RWY 32': { hash: '7e518666cc669680d646a6c6b948e8e277542b63a62bd192a5734f7763baa9f2', iaf: { LIBRI: 2000 }, intermediate: { SB322: 2000 } },
  'EKYT ILS or LOC RWY 08L': { hash: '17b5fac93ce57b96819f556210a417a6b06f5ec3a61defdced9ae35b174e3eef', iafNote: 'AAL R-260 / DME AE 5.2 NM', startAlt: 2300 },
  'EKRK NDB RWY 11 (ACFT CAT A+B)': { hash: '3d475521cd97306bad14526323cc4f5afb3401a38e435414373401e2f8f69607', iafNote: 'DME KOR 12 NM', startAlt: 3000 },
  'EKRK NDB RWY 11 (ACFT CAT C+D)': { hash: '659b0331097470e24ffe7e28670d5ec98b0440b39c700b904b9c81638867e915', iafNote: 'DME KOR 12 NM', startAlt: 3000 },
  'EKAH NDB RWY 10R': { hash: 'ecefc43bf47ae11c9069d22f7b0d8cacb22e3be884777dd3384fd0c21c2afedf', startNote: 'NDB TL', startAlt: 2000 },
  'EKAH NDB RWY 28L': { hash: '45d9e4bd66a68ac38aa02d571a5df87e3f2531b6c85481267765e8b7d51c6bd9', startNote: 'NDB TL', startAlt: 2000 },
  'EKRK ILS RWY 11 (ACFT CAT A+B)': { hash: '6fb260d1f796ee94db59b7dc45094541166ddf40a4510444afe953a4f589e9f6', startNote: 'FISKO or DME KOR 12 NM', startAlt: 3000 },
  'EKRK ILS RWY 11 (ACFT CAT C+D)': { hash: '950a4288dfb1220a6d315e14e2d7c94f2fb152d4b05d4de1eeedba81165d629b', startNote: 'FISKO or DME KOR 12 NM', startAlt: 3000 },
  'EKRK ILS RWY 21': { hash: '28cf02099402082d94e33ba1be5881f06b501090d348185973411650de55b97d', startNote: 'MALIX', startAlt: 3000 },
  'EKRN VOR RWY 11': { hash: '7cb2a0c040ea83598c854faad4832ec63b6080308b49a43e814b527ee6f3c328', startNote: 'MOQAQ or VOR ROE', startAlt: 2000 },
  'EKRN ILS RWY 29': { hash: '2ae4ef0a724a21a18d670daf8a2d33804b851a47ff7ae249c8ab929c14ec1dc2', startNote: 'ULRED or L FAU', startAlt: 2000 },
  'EKRN VOR RWY 29': { hash: '2e6126cb75f5fa3653789a6904aee5f74b6cb349c4a01beba7da7ef39755c09e', startNote: 'L FAU', startAlt: 2000 },
  'EKSP ILS RWY 10L (ACFT CAT A/B)': { hash: 'fa5654e98d1ab52da7dee7a102bcba2951cc14a38c85952550de8e50398cf470', startNote: 'TISET or L VO', startAlt: 2000 },
  'EKSP ILS RWY 10L (ACFT CAT C/D)': { hash: 'a062ec2ac6b2751dd02bec53bb8a91256358edba5c6b4df862c4fe5e6c40bce5', startNote: 'TISET or L VO', startAlt: 2000 },
  'EKSP ILS RWY 28R (ACFT CAT A/B)': { hash: '8954f855d7f22e2a0cf1310bef2b3540999d9807979bcb54a29a6e96b25b85c2', startNote: 'DINUT or L VO', startAlt: 2200 },
  'EKSP ILS RWY 28R (ACFT CAT C/D)': { hash: '50a73ad747e1afeda00f89b4291be94deb6d3daa919f2057f6b6df40c9c280cc', startNote: 'DINUT or L VO', startAlt: 2200 },
};

// Altitudes read by hand from the plan and profile views of charts whose coding
// sheet prints none. RK366 has no published altitude on either RNAV 11 chart.
const chartAltitudes = {
  'EKRK RNAV (GNSS) RWY 03 - 1': { hash: 'f6a78e523aeae199f4ea9456d2bcc1cb571b7aebb8780bc9f646ad32dd656517', altitudes: { GATMA: 3000, SISVA: 3000, EGABA: 2000, RK376: 3000, RK375: 3000, RK374: 2000 } },
  'EKRK RNAV (GNSS) RWY 11 - 1 (ACFT CAT A+B)': { hash: '7e855fd9b3ca177002c89bbf0581c00341028470f5b09d7613be279b9bf5a253', altitudes: { RK365: 3000, RK364: 3000, RK363: 2000 } },
  'EKRK RNAV (GNSS) RWY 11 - 1 (ACFT CAT C+D)': { hash: 'acd2818d27d4cdc9dc2426c62da5184009489b3d9a1a03d6cd8495cb1b7d9b6c', altitudes: { RK365: 3000, RK364: 3000 } },
  'EKRK RNAV (GNSS) RWY 29 - 1': { hash: 'f24190d06b04be4a1e17798862a003e3fc251b1c4d3df5941bfffade24eb1efe', altitudes: { NUSMO: 2000, VIBUM: 2000, SOTAS: 2000, RK292: 2000 } },
  'EKSB RNP RWY 14 - 1': { hash: '6cd9654afd06326f38e0ba1e682fef0fbab9d3a22cf07e5b225d1a5dbfb19679', altitudes: { BUKAL: 2000, KELEP: 2000, LONPA: 2000 } },
  'EKKA RNP RWY 09R - 1': { hash: '6625e98535f2ca51cfa2507308fbe4ddc72e51a68b49c7df8ea6ceacf19e74b2', altitudes: { EBISO: 2000, BAMRU: 2000 } },
  'EKKA RNP RWY 27L - 1': { hash: '0ffa23933d4ae76dd5b2a9fb2b70434be6761995226276a229f6e5069b68c658', altitudes: { LIRGO: 2000, GIROG: 2000 } },
  'EKKA ILS or LOC RWY 09R': { hash: 'ad94af1fd78a5d6b89623b1be01166bb858509a435a53ff2862df6389cc763eb', altitudes: { BAMRU: 2200, EBISO: 2200, REVBO: 2200 } },
  'EKKA ILS or LOC RWY 27L': { hash: 'd5ac38a8eb310cd70e89ba121516efc8269f0dbe868d30ea8bfb84ff8b5e0904', altitudes: { GIROG: 2300, LIRGO: 2300, RIKSU: 2300 } },
};

export function mapKey(airport, title) {
  return title.startsWith(`${airport} `) ? title : `${airport} ${title}`;
}
export function isReviewedMap(airport, title) {
  return isKarupMap(title) || Object.hasOwn(conventional, mapKey(airport, title));
}

function requireReviewed(key, hash, bytes) {
  if (createHash('sha256').update(bytes).digest('hex') !== hash) throw new Error(`Recheck chart labels for ${key}`);
}

function applyMap(chart, key, charts, bytes) {
  const { hash, iaf, intermediate, ...text } = conventional[key];
  requireReviewed(key, hash, bytes);
  Object.assign(chart, text);
  if (text.iafNote && key.startsWith('EKRK ')) chart.starts = [{ role: 'IAF', name: 'FISKO', lat: decimal(55, 41, 5), lon: decimal(11, 46, 16), alt: text.startAlt }];
  if (!iaf) return;
  const source = charts.find(c => c.title.replace(/^\d+\.\s*/, '') === key.replace(/ILS(?: or LOC)?/, 'RNP') + ' - 2');
  chart.starts = Object.entries({ ...iaf, ...intermediate }).map(([name, alt]) => {
    const point = source?.starts?.find(f => f.name === name);
    if (!point) throw new Error(`Missing coordinates for ${key}: ${name}`);
    return { ...point, role: Object.hasOwn(iaf, name) ? 'IAF' : 'IF', alt };
  });
}

function applyAltitudes(key, title, charts, bytes) {
  const { hash, altitudes } = chartAltitudes[key];
  requireReviewed(key, hash, bytes);
  const source = charts.find(c => c.starts && codingTitle(c.title) === codingTitle(title));
  for (const [name, alt] of Object.entries(altitudes)) {
    const fix = source?.starts.find(f => f.name === name);
    if (!fix || fix.alt !== undefined) throw new Error(`Recheck altitude at ${name} for ${key}`);
    fix.alt = alt;
  }
}

const codingSheet = /^(?:EK[A-Z]{2} (?:RNP|ILS(?: or LOC(?: [ZY])?)?)|RNAV \(GNSS\)) RWY \d{2}[LRC]? [-–] 2(?: \((?:ACFT CAT [A-Z]\+[A-Z]|CAT [I+ ]+)\))?$/;

export async function refreshStarts(snapshot) {
  const { getDocument } = await import('pdfjs-dist/legacy/build/pdf.mjs');
  for (const [airport, charts] of Object.entries(snapshot.airports)) {
    // Read coding sheets before maps which reference named coordinates.
    const stage = c => {
      const key = mapKey(airport, c.title.replace(/^\d+\.\s*/, ''));
      return Object.hasOwn(conventional, key) || Object.hasOwn(chartAltitudes, key) ? 1 : 0;
    };
    for (const chart of [...charts].sort((a, b) => stage(a) - stage(b))) {
      const title = chart.title.replace(/^\d+\.\s*/, '');
      const key = mapKey(airport, title);
      const parsed = isKarupMap(title) || codingSheet.test(title);
      if (!parsed && !stage(chart)) continue;
      if (!isNaviairPdfUrl(chart.url)) throw new Error(`Invalid PDF URL for ${title}`);
      const response = await fetch(chart.url, { redirect: 'error', signal: AbortSignal.timeout(30_000) });
      if (!response.ok) throw new Error(`${title}: HTTP ${response.status}`);
      const data = new Uint8Array(await response.arrayBuffer());
      for (const field of ['starts', 'faf', 'legs', 'iafNote', 'startNote', 'startAlt']) delete chart[field];
      if (conventional[key]) {
        applyMap(chart, key, charts, data);
        continue;
      }
      if (parsed) {
        // pdf.js takes ownership of the buffer it is given.
        const task = getDocument({ data: data.slice() });
        try {
          const pdf = await task.promise;
          if (pdf.numPages !== 1) throw new Error(`Unexpected page count for ${title}`);
          const page = await pdf.getPage(1);
          const { items } = await page.getTextContent();
          chart.starts = extractStarts(items, airport, codingTitle(title));
          if (!isKarupMap(title)) Object.assign(chart, extractRoute(items, key));
        } finally {
          await task.destroy();
        }
      }
      if (chartAltitudes[key]) applyAltitudes(key, title, charts, data);
    }
  }
  snapshot.startsRetrieved = new Date().toISOString();
}
