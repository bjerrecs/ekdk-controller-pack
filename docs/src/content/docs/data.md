---
title: Data and sources
description: Where the information comes from and what it does not cover.
---

**For VATSIM simulation only.** Do not use it for real-world navigation.

| Information | Source |
| --- | --- |
| Fixes, altitudes, routes, ILS frequencies and runways | [NAVIAIR AIP Denmark](https://aim.naviair.dk/) |
| Ground layouts | © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), ODbL |
| Wind | METARs from EuroScope and VATSIM |
| Active runways | Your EuroScope settings |
| EKCH procedures | Summarised from AIP Denmark |

- Altitudes are the minimums printed on the charts, not clearances.
- "No published fix" and "No ILS" mean the chart has none. Nothing is filled in by guessing.
- The information is a copy taken when it was packaged. Check the published chart when it matters.

## Network use

The plugin contacts GitHub when EuroScope starts, to look for updates, and VATSIM's METAR service while the wind rose is open. It sends nothing about you or your session.

## Something wrong?

[Report it on GitHub](https://github.com/bjerrecs/ekdk-controller-pack/issues) with the airport, runway and approach type.
