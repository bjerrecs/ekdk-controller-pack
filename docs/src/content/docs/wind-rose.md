---
title: Wind rose
description: METAR wind against the runway you are looking at.
---

Click the compass icon after the runways to open the wind rose. Click it again to close it.

![The wind rose below the bar: 270 degrees, 17 knots gusting 28, against runway 22L](../../assets/wind-rose.png)

- **Centre:** wind direction, speed and gust.
- **Red wedge:** where the wind comes from.
- **Orange arc:** the range when the METAR gives a variable direction, such as `240V300`.
- **Grey strip:** the runway you chose, or the active arrival runway if you have not chosen one.
- **Bottom line:** headwind and crosswind for that runway, with the gust after `G`. A tailwind is orange.
- **Top right:** the time of the METAR. It turns orange after 75 minutes.

Directions are true, as in the METAR. A runway therefore sits a few degrees away from its number.

The wind comes from METARs EuroScope receives. While the wind rose is open the plugin also asks VATSIM's METAR service, at most once a minute.
