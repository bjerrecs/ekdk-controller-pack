# Packaged reference data

Run `node scripts/generate-data.mjs` from any directory to rebuild
`data/reference.json` offline. It reads the airport list, runway and ground snapshots
in `scripts/lib`, plus `data/charts.snapshot.json`. No dependency installation or network
access is needed for this default operation.

To update the public published catalogue, install dependencies with `npm ci` and run
`node scripts/generate-data.mjs --refresh-charts`. This uses the
public `naviair-charts` aerodrome catalogue API for AIP Denmark. Network errors,
invalid chart URLs, missing airports/ADCs and suspicious catalogue reductions fail
before replacing packaged data. Review catalogue changes before distributing;
count-based checks cannot detect every possible partial upstream response.

`--refresh-charts` also downloads the published ILS/LOC, RNP and RNAV (GNSS) sheet 2
PDFs and the reviewed single-page charts listed below.
Use `node scripts/generate-data.mjs --refresh-starts` to
re-read only those PDFs from the existing catalogue. Both modes require `pdfjs-dist`.
`startsRetrieved` dates the PDF extraction; each `starts` list in the snapshot
belongs to the adjacent NAVIAIR URL.

Fixes come from three kinds of source, and each fix keeps the `role` its own
chart prints: `IAF`, `IF` or `IAF/IF`.

- **Coding sheets (sheet 2).** Waypoint rows whose function is IAF, IF or a
  combination supply the name and coordinates. A transition that repeats a
  waypoint must repeat the same role and position. The `IF` path descriptor in
  a leg table is not a role and is ignored. Every sheet must yield at least one
  IAF and one IF, otherwise the refresh aborts for review.
- **Karup ILS/LOC maps for 09R and 27L.** The parser pairs each IAF or IAF/IF
  label on the plan view with the name and coordinates directly beneath it. A
  change to the expected three distinct fixes requires review.
- **Reviewed conventional charts** (`conventional` in `approach-starts.mjs`).
  EKAH ILS 10R and 28L and EKSB ILS or LOC 32 print role labels but no
  coordinates. Their roles were read from the chart by hand; coordinates are
  looked up by waypoint name on the same airport's RNP coding sheet. EKYT ILS
  or LOC 08L and EKRK NDB 11 define an IAF by radial or DME only, so the text
  goes in `iafNote` and no point is projected (EKRK NDB 11 also charts FISKO
  with coordinates). Each entry is pinned to the SHA-256 of the reviewed PDF: a
  changed chart aborts the refresh until the labels are read again and the hash
  is updated.

Each fix also carries `alt`, the altitude in feet its chart publishes there:

- Coding sheets print it in the leg tables. Only transitions are read, never the
  legs after the runway or a missed approach table. `+3000` (at or above) and
  `@2000` (at) are both stored as the number. Two different altitudes for the
  same fix abort the refresh.
- Where the sheet prints none (Roskilde RNAV, Sonderborg RNP 14 and Karup), it
  was read by hand from the plan and profile views (`chartAltitudes`), pinned to
  the PDF's SHA-256 like the conventional charts. RK366 on Roskilde RNAV 11 has no
  published altitude and is left empty.
- Charts that label no IAF store where the procedure begins as text in `startNote`
  and its altitude in `startAlt`. `startAlt` also serves the point in `iafNote`.

Coding sheets also supply `faf`, the final approach fix, and `legs`, the coded path from each
initial and intermediate fix (`approach-routes.mjs`). The plugin draws these on the scope.
ILS entries carry `ils` with the localizer `frequency`, `identifier` and magnetic `course`,
read from the ILS chart by `scripts/lib/ils-service.js`. Roskilde 03, 11 and 29
publish no altitude at the FAF.

MSA, arrival sector and missed approach altitudes are not used. ILS and RNP charts
can publish different altitudes at the same fix, as at Karup; both are kept.

North/east DMS values are converted to decimal degrees rounded to seven places.
Unexpected or unreadable rows abort the refresh. A chart that prints no IAF or
IF label gets no `starts`, even when it names an entry fix.

Offline generation shares these lists across numbered sheets of the same
airport and exact procedure title, preserving runway suffixes and aircraft
categories. No `starts` property is emitted without a matching source, and no
role is carried from one procedure to another.

The catalogue snapshot records retrieval time and each entry's published effective
and withdrawal dates where supplied. `generatedAt` is the packaging time, not an
AIRAC validity claim. Airport `source` retains the runway snapshot's original
retrieval/effective dates; ground geometry retains its own attribution and retrieval
date (including OpenStreetMap ODbL attribution). Refreshing charts does not update
runway measurements or ground geometry. These schematics and packaged snapshots
are simulation references, not operational navigation data.

Each output chart corresponds to exactly one published catalogue entry. Types and
runway associations come from its title; unrecognised titles remain `other` and
unknown runway associations remain empty. Combined ILS/LOC charts are `ILS`;
standalone LOC charts are `LOC`. No runway/procedure combinations are synthesized.

Verify with `node --test tests/data.test.js`.

`data/procedures.txt` is written by hand; its format is described at the top of the file. The same test
checks that its headings name supported airports, runways and approach types.

## Configuring approaches and publishing AIRAC updates

`data/approaches.json` is the complete, editable approach list, grouped by ICAO.
The generator rewrites it from the chart snapshots. Review manual edits before
regenerating. Keep all supported airports; use an empty array for an airport
without approaches. Each entry has a unique `name` per airport,
`title`, `runway` matching a bundled runway end, `type` (ILS, LOC, RNP,
NDB or VOR), and a NAVIAIR HTTPS PDF `url`. Optional `starts` lists the published
initial and intermediate fixes as `role` (`IAF`, `IF` or `IAF/IF`; `IAF` when
omitted), a `name` of up to six capital letters or digits, and `lat` and `lon`
in decimal degrees, at most 32 per approach, plus an optional `alt` in whole feet
(500 to 10000). Each one is drawn on the radar when the approach is selected.
Optional `iafNote` (64 characters at most) describes an IAF that has no
coordinates, and `startNote` the point where a chart without any IAF begins; the
panel shows both as text only. Optional `startAlt` is the altitude at that point.
Omit unknown fixes and altitudes.
Since 1.1, optional `faf` (`name`, `lat`, `lon`, `alt`), `legs` (lists of at least two fixes)
and `ils` (`frequency` such as `109.50`, `identifier`, `course` in three digits) add the route and
localizer. Older cores ignore them. If a file lacks them, the core uses its embedded values
for a chart with the same PDF address.
A separate `data/approaches.local.json` in the same format takes priority for
local testing. Remove it to resume automatic selection. Reload after editing.

1. Refresh with `node scripts/generate-data.mjs --refresh-charts`
   or edit the standalone file directly. Verify new/withdrawn procedures and fixes.
2. Set `effective` to the activation time in UTC (`YYYYMMDDHHmmss` string).
   Generation defaults to packaging time. For a future cycle set its actual
   effective time before publishing. Use a later timestamp for corrections.
3. Run `node --test tests/data.test.js`. Commit the reviewed JSON and
   push a matching `airac-YYYYMMDDHHmmss` tag to publish the JSON and SHA-256
   via `airac.yml`. Ordinary pushes do not publish. No DLL rebuild needed.

The loader checks the most recent 20 GitHub releases at initialization.
The newest effective stable data release is verified and staged in `data/airac/`.
The core uses it when it is newer than the list built into that version. Future releases wait until the first startup at or after their UTC timestamp.
Invalid or incompatible data falls back to an older valid file or embedded data.
New airports or runway designators require updating the underlying reference too.
