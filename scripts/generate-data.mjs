import { readFile, mkdir, writeFile, rename } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { resolve } from 'node:path';
import { airports } from './lib/airports.js';
import { codingTitle, isReviewedMap, refreshStarts } from './approach-starts.mjs';
import { refreshIls, validRoute } from './approach-routes.mjs';
import { chartGroup, isNaviairPdfUrl, parseApproachTitle } from './lib/chart-policy.js';

const root = new URL('../', import.meta.url);
const dataDirectory = new URL('../data/', import.meta.url);
const validAltitude = alt => Number.isInteger(alt) && alt >= 500 && alt <= 10000;
const degrees = value => {
  const [, d, m, s, side] = value.match(/^(\d{2,3}) (\d{2}) (\d{2}\.\d+)([NE])$/) ?? [];
  if (!side) throw new Error(`Invalid threshold coordinate ${value}`);
  return Number((+d + m / 60 + s / 3600).toFixed(7));
};
const readJson = async url => JSON.parse(await readFile(url, 'utf8'));
export const proceduresUrl = 'https://wiki.vatsim-scandinavia.org/books/danish-airports-charts';

export function classifyChart(chart, airport) {
  if (!chart.title || !chart.name || !isNaviairPdfUrl(chart.url)) throw new Error(`Invalid published chart for ${airport.id}`);
  const title = chart.title.replace(/^\d+\.\s*/, '');
  const approach = chartGroup({ title }) === 'Approaches' ? parseApproachTitle(title, airport.id) : null;
  const type = approach ? (/\bLOC\b/i.test(approach.name) && !/\bILS\b/i.test(approach.name) ? 'LOC' : approach.type) : /\bADC\b/i.test(title) ? 'ADC' : 'other';
  return { title, name: chart.name, url: chart.url, runway: approach && airport.runways.includes(approach.runway) ? approach.runway : '', type };
}

export function buildReference(runwayData, groundData, snapshot, generatedAt = new Date().toISOString()) {
  if (snapshot.schema !== 1 || !Number.isFinite(Date.parse(snapshot.retrieved))) throw new Error('Invalid catalogue snapshot');
  return { schema: 1, generatedAt, airports: airports.map(airport => {
    const physical = runwayData[airport.id];
    const ground = groundData[airport.id];
    const catalogue = snapshot.airports[airport.id];
    if (!physical || !ground || !Array.isArray(catalogue) || !catalogue.length) throw new Error(`Missing snapshot for ${airport.id}`);
    const runways = airport.runways.map(id => {
      const threshold = physical.thresholds.find(value => value.runway === id);
      if (!threshold || !['length', 'width', 'magneticBearing'].every(key => Number.isFinite(threshold[key])) || !threshold.surface) throw new Error(`Invalid runway ${airport.id} ${id}`);
      return { id, length: threshold.length, width: threshold.width, surface: threshold.surface, magneticBearing: threshold.magneticBearing, lat: degrees(threshold.latitude), lon: degrees(threshold.longitude) };
    });
    const { url, publisher, retrieved, effective } = physical.source;
    const sources = new Map();
    for (const chart of catalogue.filter(entry => entry.starts)) {
      const key = codingTitle(chart.title);
      const mapSource = isReviewedMap(airport.id, key);
      if (sources.has(key) || (!mapSource && !/ [-–] 2(?: |$)/.test(chart.title)) || !Array.isArray(chart.starts) || !chart.starts.length ||
        chart.starts.some(({ name, role, lat, lon, alt }) => (alt !== undefined && !validAltitude(alt)) || !['IAF', 'IF', 'IAF/IF'].includes(role) || !/^[A-Z0-9]{5}$/.test(name) || !Number.isFinite(lat) || Math.abs(lat) > 90 || !Number.isFinite(lon) || Math.abs(lon) > 180)) {
        throw new Error(`Invalid approach starts for ${key}`);
      }
      if (chart.faf && !validRoute(chart)) throw new Error(`Invalid approach route for ${key}`);
      sources.set(key, chart);
    }
    const charts = catalogue.map(entry => {
      const chart = classifyChart(entry, airport);
      const { starts, faf, legs } = sources.get(codingTitle(chart.title)) ?? {};
      if (['RNP', 'ILS', 'LOC', 'NDB', 'VOR'].includes(chart.type) && chart.runway && starts) Object.assign(chart, { starts }, faf ? { faf, legs } : {});
      if (chart.type === 'ILS' && entry.ils) {
        if (!/^1(?:08|09|10|11)\.\d{2}$/.test(entry.ils.frequency) || !/^[A-Z]{2,4}$/.test(entry.ils.identifier) || !/^\d{3}$/.test(entry.ils.course)) throw new Error(`Invalid ILS reference for ${chart.title}`);
        chart.ils = entry.ils;
      }
      if (entry.startAlt !== undefined && !validAltitude(entry.startAlt)) throw new Error(`Invalid start altitude for ${chart.title}`);
      if (chart.runway) for (const field of ['iafNote', 'startNote', 'startAlt']) if (entry[field]) chart[field] = entry[field];
      return chart;
    });
    if (!charts.some(chart => chart.type === 'ADC')) throw new Error(`Missing ADC for ${airport.id}`);
    return { id: airport.id, name: airport.id === 'EKSB' ? 'Sonderborg' : airport.name, runways, source: { url, publisher, retrieved, effective }, ground, charts, proceduresUrl };
  }) };
}

export function approachPackage(reference) {
  const effective = reference.generatedAt.replace(/\D/g, '').slice(0, 14);
  return { schema: 1, effective, airports: Object.fromEntries(reference.airports.map(airport =>
    [airport.id, airport.charts.filter(chart => chart.runway && !['ADC', 'other'].includes(chart.type))])) };
}

export function validateRefresh(reference, previous) {
  for (const airport of reference.airports) {
    const old = previous?.airports.find(value => value.id === airport.id);
    if (old && (airport.charts.length < old.charts.length / 2 ||
      (old.charts.some(chart => !['ADC', 'other'].includes(chart.type)) && !airport.charts.some(chart => !['ADC', 'other'].includes(chart.type))))) {
      throw new Error(`Suspiciously incomplete catalogue for ${airport.id}; packaged files preserved`);
    }
  }
}

async function atomicJson(url, value) {
  const temporary = new URL(`${url.href}.tmp`);
  await writeFile(temporary, `${JSON.stringify(value, null, 2)}\n`);
  await rename(temporary, url);
}

export async function generate({ refresh = false, startsOnly = false } = {}) {
  const runwayData = await readJson(new URL('scripts/lib/runway-data.json', root));
  const groundData = await readJson(new URL('scripts/lib/taxiway-data.json', root));
  let snapshot;
  if (refresh) {
    const { NaviairClient } = await import('naviair-charts');
    const client = new NaviairClient({ fetch: (input, options) => fetch(input, { ...options, signal: AbortSignal.timeout(30_000) }) });
    snapshot = { schema: 1, publisher: 'NAVIAIR · AIP Denmark', url: 'https://aim.naviair.dk/', retrieved: new Date().toISOString(), airports: {} };
    for (const airport of airports) {
      const charts = await client.getAerodromeCharts(airport.id, { publication: 'aip-dk' });
      snapshot.airports[airport.id] = charts.map(chart => ({ title: chart.title, name: chart.name, url: chart.url, effective: chart.publishAt?.toISOString() ?? null, withdrawn: chart.unpublishAt?.toISOString() ?? null }));
    }
  } else snapshot = await readJson(new URL('charts.snapshot.json', dataDirectory));
  if (refresh || startsOnly) {
    await refreshStarts(snapshot);
    await refreshIls(snapshot, (id, entry) => {
      const chart = classifyChart(entry, airports.find(airport => airport.id === id));
      return chart.type === 'ILS' ? chart.runway : '';
    });
  }
  // Validate the entire candidate before replacing either packaged file.
  const reference = buildReference(runwayData, groundData, snapshot);
  if (refresh) {
    let previous;
    try { previous = await readJson(new URL('reference.json', dataDirectory)); }
    catch (error) { if (error.code !== 'ENOENT') throw error; }
    validateRefresh(reference, previous);
  }
  await mkdir(dataDirectory, { recursive: true });
  if (refresh || startsOnly) await atomicJson(new URL('charts.snapshot.json', dataDirectory), snapshot);
  await atomicJson(new URL('reference.json', dataDirectory), reference);
  await atomicJson(new URL('approaches.json', dataDirectory), approachPackage(reference));
  return reference;
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2);
  if (args.length > 1 || args.some(arg => !['--refresh-charts', '--refresh-starts'].includes(arg))) throw new Error('Usage: node scripts/generate-data.mjs [--refresh-charts | --refresh-starts]');
  await generate({ refresh: args.includes('--refresh-charts'), startsOnly: args.includes('--refresh-starts') });
}
