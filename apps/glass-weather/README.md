# glass-weather — Weather

Status: **written 2026-12-18 (native apps batch B, 27->57 parity);
compile verified against `build/prefix` (glass-ui prebuilt);
qmllint(0)+offscreen-smoke(3s, clean log) verified against a locally
built glass-ui in `build/prefix-batchb` (the shared prefix's qmltypes
are from a newer Qt and trip local qmllint 6.4 with import warnings
unrelated to this app); NOT yet wired into
`profile/packages.x86_64` or the `glass-apps` metapackage — parent
wires shared files. ISO not rebuilt in this batch; Arch/VM session
test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: you add a place by name; it is geocoded and its forecast fetched live from Open-Meteo (no API key). Saved places persist as JSON in the app data folder. Offline or unknown places show an honest error — no weather is ever invented.

Real data only; nothing seeded or faked. Honest stubs are labelled in
the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-weather/PKGBUILD`).

Update 2026-12-18 (Apps A4): search-as-you-type place picker (6
geocoding suggestions), condition-tinted hero with drawn glyphs,
24-hour strip, 7-day temperature range bars, details grid (feels
like, wind+gusts+compass, UV, humidity/dew point, precipitation,
pressure, cloud cover, visibility, sunrise/sunset), °C/°F toggle
(persisted), last-forecast snapshot persisted and shown marked
stale when a refresh fails (incl. Open-Meteo 429 rate-limit, named
as such). Compile + qmllint clean; full-data screenshot verified
live (Pune/Mumbai) before the shared egress IP hit Open-Meteo's
daily limit — screenshots/apps-a-weather.png currently shows the
honest rate-limit state and should be retaken on a fresh quota.

Polish (2026-12-18, apps8 team5): sidebar cards in reference layout
(name / place-local time / condition / H:L, `utcOffset` now stored
from Open-Meteo), hover lift + hover remove button, search-panel
fade/scale, detail crossfade on place switch, hero gradient +
AQI marker + 10-day range bars animated, detail-card hover.
Fix: H:/L: row showed "—" with no forecast (undefined visible).
Compile + qmllint 0; screenshots `apps8/team5/weather-{dark,light}.png`
show Pune/Mumbai/Bengaluru saved with the honest Open-Meteo
rate-limit error — the shared egress IP's daily quota was exhausted,
so no live-data screenshot this round; retake on fresh quota.
Team 3 audit (2026-12-18): places.json save is atomic; removing a
place before the selected one keeps the same place selected;
minimum window 860x560. Still missing: no location auto-detect,
no notifications/severe-weather alerts, Open-Meteo only.

Update 2026-12-18 (location + alerts): Current Location via GeoClue2
(system D-Bus `org.freedesktop.GeoClue2`, DesktopId
`org.glassos.Weather`, neighbourhood accuracy; toolbar globe button,
sidebar row, File menu, empty-state button). No IP-based fallback —
failure (no service / not authorised / timeout) says so and points at
manual search. The fix becomes a persistent "current location" place
(name via BigDataCloud reverse geocode, labelled; restored fixes are
marked last-known until re-located). Severe-weather alerts per place:
Open-Meteo forecast thresholds (thunder/hail, gusts, rain, snow,
heat/cold, fog, UV — labelled derived, not official) plus official
National Weather Service alerts (`api.weather.gov`) for US
coordinates, shown in a banner/list with severity chips, source and
expandable detail, a quiet "no alerts · checked" line, and a sidebar
badge. New severe/extreme (and official Warning) alerts notify once
via `org.freedesktop.Notifications`; notified ids persist in
places.json. Qt6::DBus added to CMake. NOT compile-verified in this
batch (no-build instruction): qmllint parses clean apart from
missing-import warnings; needs a build + a GeoClue2-agent session and
a US place to verify live.

GeoClue hardening pass (2026-12-18, Task A): one GeoClue2 client is
kept and Stop()ed between sessions (DeleteClient+GetClient raced);
each session carries a generation so watchers from a timed-out
attempt cannot apply into or kill the next; DesktopId/accuracy
property sets and the LocationUpdated subscription are checked, not
assumed; AccessDenied is reported as not-authorised; a cached
Client.Location fix is only accepted when its Timestamp is fresh
(<=5 min), a signal fix older than that is applied marked
last-known with its real fix time (locationUpdated is the fix time,
not "now"); missing Longitude / NaN coordinates are rejected instead
of becoming (lat, 0); coarse fixes (>10 km) are labelled; timeout is
30 s and mentions the authorisation prompt. Still no IP fallback —
GeoClue2 failure always falls back to manual search, and the QML
footer now also discloses the BigDataCloud place-name lookup.
Compile-verified standalone in this pass (Qt 6.4, moc + -Wall
-Wextra, qmllint parse); still needs a live GeoClue2-agent session
(authorisation prompt, cached vs signal fix, coarse source).

Update 2026-12-19 (place reorder): saved places can be reordered —
hover chevrons on the sidebar card (end buttons dim, never vanish),
File ▸ Move Place Up/Down, and Ctrl+Shift+Up/Down for the selected
place. Order + adjusted selection persist together in places.json;
the selection keeps pointing at the same place after a move, and
in-flight fetches (keyed by coordinates) are unaffected. Ordering
logic is pure in `src/placeorder.*` with a harness in `tests/`
(36 checks: bounds, adjacent/long moves, selection-follows,
no-op/invalid rejection, payload rides along). Full app build +
qmllint (no new warnings) + offscreen smoke verified.

Place nicknames (Dec 19, 2026): File ▸ Rename Place… (or
double-click a sidebar card) sets a nickname ("Home") shown in
the sidebar, hero, alerts and notifications, with the geocoded
name kept as the hero subtitle; empty clears it. Nickname is
stored beside the name in places.json (trimmed, 40-char cap),
so coordinate-keyed fetches and the current-location place
survive renames and re-locates. Pure logic in
src/placeorder.* — harness now 47 checks. Build + offscreen
smoke verified; qmllint shows 5 pre-existing Theme.lineHeightBody5
warnings against the shared prefix (not from this change).

Keyboard/a11y (Dec 19, 2026): sidebar place cards were mouse-only
(Accessible name, no press/Tab; remove/reorder hover-only with no
press action), as were search suggestions and the Current Location
row. Cards now Tab with a focus ring, Space/Return/keypad-Enter
select, Up/Down select and focus the neighbour, Delete opens the
remove confirm, F2 renames; hover buttons appear on card focus too,
and remove/move (with Already first/last at the ends), search rows
and the location row all take Accessible press through the same
handlers as click. Adding a search result now clears the sidebar
field as well as the hidden toolbar field. Verified: placeorder
harness 47 checks, full build clean, qmllint only the pre-existing
unqualified-Weather/lineHeightBody5 classes, 5 s offscreen smoke
(only the pre-existing lineHeightBody5 undefined warnings). Live
keyboard traversal in a real session still owed.

Alert expand keyboard/a11y (Dec 19, 2026): a severe-weather
alert's Show more/less was mouse-only, so the full official
detail was unreachable by keyboard or screen reader. It now
Tabs (underline is the focus cue on the red plate),
Space/Return/keypad-Enter and Accessible press ("Show more:
<title>") run the same toggle() as click. Verified: full build
clean, qmllint only the 5 pre-existing Theme.lineHeightBody5
warnings, placeorder harness 47 checks, 5 s offscreen smoke
(only those pre-existing undefined warnings). Needs a live
alert (US place or severe forecast) to verify in session.

Copy Weather Summary (Dec 19, 2026): File ▸ Copy Weather Summary,
the toolbar copy button, or Ctrl+Shift+C (Ctrl+C stays with text
fields) puts a plain-text summary of the selected place on the
clipboard — nickname/geocoded name + region, condition, temperature
and feels-like, H/L, wind/gusts, humidity, precipitation, UV, AQI,
sunrise/sunset, next six hours, tomorrow, and any alerts with their
official/derived labelling — in the current °C/°F units with the
same rounding as the UI, plus an Updated/Stale + source footer.
Fields the API omitted are left out (never zero-filled); a place
with no forecast copies nothing and says so. Formatting is pure in
`src/summary.*` with a harness in `tests/`
(`run-summary-test.sh`); the backend owns the QClipboard write.
Verified: summary harness, placeorder harness, full build,
qmllint, offscreen smoke (details in the change report). Live
paste into another app in a real session still owed.

Air Quality Map (Dec 19, 2026): the labelled "no map is drawn"
stub is closed — the panel now shows a real OpenStreetMap tile map
centred on the selected place, with an AQI-coloured marker and
name/AQI chip, zoom in/out buttons (also View menu, double-click,
and +/- when the map has keyboard focus; zoom persisted in
places.json), and the required © OpenStreetMap contributors
attribution. Layout math is pure in `src/maptiles.*` (Web Mercator,
antimeridian wrap, pole clamp, invalid-input and non-PNG rejection)
with a harness in `tests/` (`run-maptiles-test.sh`, 47 checks). The
backend fetches only the visible tiles (max 4 at a time, identifying
User-Agent, viewport clamped so it can never bulk-download), caches
them on disk for 30 days under a 64 MB cap, keeps an expired tile on
screen while refreshing it, and a tile that cannot be fetched
(offline) leaves an honest gap with a note + Retry — never a fake
map. The map is Accessible (place, coordinates, AQI, zoom) and the
footer discloses the tile source/cache. Verified: maptiles (47) +
placeorder (47) + summary (44) harnesses, full build, qmllint (only
the pre-existing Theme.lineHeightBody5 warnings), and a 12 s
offscreen smoke with a seeded Pune snapshot that live-fetched and
cached the real z10 tiles (10/721/458 + 10/722/458, 256x256 PNGs)
with only those pre-existing warnings in the log. Visual check +
keyboard traversal in a real session still owed.

Wind/pressure units (Dec 19, 2026): wind and pressure units are
now their own View-menu choices, independent of the °C/°F toggle —
wind km/h / mph / m/s / knots, pressure hPa / inHg / mmHg —
persisted in places.json (`windUnit`/`pressureUnit`). A store from
before this starts from the old behaviour (mph iff °F, hPa) and a
corrupt stored value falls back the same way, never to a guessed
unit; after that, temperature toggles never move the wind unit.
Stored measurements stay metric; conversion/formatting is pure in
`src/units.*` (exact factors, m/s one decimal, inHg two decimals,
missing/negative measurements show "—") with a harness in `tests/`
(`run-units-test.sh`, 54 checks). The Wind/Wind Gusts cards, the
pressure gauge (now also Accessible as "Pressure <value>"), the
copied summary (which gains a Pressure line) and newly derived
gust alerts all speak the chosen units; a gust alert already in a
saved snapshot keeps its old unit until the next refresh, since
alert text is baked at fetch time. Precipitation (mm), visibility
(km) and elevation (m) are still metric-only. Verified: units
(54) + summary (53) + placeorder (47) + maptiles (47) harnesses,
full build, qmllint (only the pre-existing Theme.lineHeightBody5
warnings), and a 6 s offscreen smoke seeded with a kn/inHg store
(units round-tripped through load/save; only those pre-existing
warnings in the log). Picking units from the View menu in a real
session still owed.

Precipitation/distance units (Dec 19, 2026): closes the metric-only
remainder the wind/pressure update left — precipitation mm/inches
(snow cm/inches) and distance km/miles (visibility, elevation
m/ft following it) are their own View-menu choices, persisted in
places.json (`precipUnit`/`distanceUnit`). These were metric-only
even for °F users, so a pre-existing or corrupt store starts metric
for everyone (no °F chaining to migrate from). Stored measurements
stay metric; conversion/formatting is pure in `src/units.*` (exact
25.4 mm/in, 1.609344 km/mi, 0.3048 m/ft; inches two decimals,
missing/negative "—", below-sea-level elevation keeps its sign).
The Precipitation/Visibility cards, map + footer elevation, the
copied summary (which gains a Visibility line) and newly derived
rain/snow/fog alerts all speak the chosen units; alert text in a
saved snapshot keeps its old unit until the next refresh. Also from
the broken-icon audit (docs/LIQUID_GLASS_AND_ICONS_RESEARCH.md): map
zoom +/− are GlassIcon plus/minus, not unicode text glyphs, and the
metainfo declares `<icon type="stock">org.glassos.Weather</icon>`.
Every other GlassIcon name the app uses (globe/copy/refresh/plus/
minus/x/chevron-down/warning/bell/weather/trash) exists in
glass-ui; the hicolor tile deletion and Weather→org.gnome.Weather
alias are shell-team systemic items, not touched here. Verified:
units (87) + summary (59) + placeorder (47) + maptiles (47)
harnesses and backend.cpp syntax against Qt 6.4 headers extracted
from the noble .debs (VM apt state was wiped; system Qt absent),
qmllint with only the pre-existing unqualified-Weather /
Theme.lineHeightBody5 classes. Full app build, offscreen smoke and
picking units in a real session still owed.

Derived metrics + pinning (Dec 19, 2026): new pure module
`src/derived.*` (harness `tests/run-derived-test.sh`, 111 checks)
computes comfort metrics from the real fetched measurements, each
only inside its formula's published domain — NWS Rothfusz heat
index (>= 80 °F), Environment Canada wind chill (<= 10 °C and
wind > 4.8 km/h), Magnus dew point, Stull wet-bulb, absolute
humidity — plus Beaufort force, 16-point compass (was 8), WHO UV
category/advice, EPA AQI category, visibility/cloud words, 3 h
pressure tendency (hourly `pressure_msl` now fetched), daylight
length/solar noon/sun-arc progress, next-24 h precipitation
outlook (peak chance/hour, first likely hour, total mm, wet
hours; hourly entries now also carry precip/feels/humidity),
10-day insights (warmest/coldest/wettest, average high/low, total
precip), alert severity roll-up, and cache-age tiers/labels from
a new real `fetchedAt` epoch stamped on each successful fetch
(distinct from the place-local forecast time; snapshots from
before this show no age rather than a guessed one). Derived
fields are stamped into the place map at fetch time and removed
when a formula stops applying, never zero-filled. UI: sunrise/
sunset arc card with sun dot at place-local progress + daylight/
solar-noon (Accessible), hourly precipitation-probability bars +
peak/24 h outlook header, COMFORT and 10-DAY OUTLOOK cards,
feels-like driver, Beaufort/UV-advice/dew-comfort/pressure-trend/
visibility/cloud words in their cards, alert roll-up line in the
banner, hero "fetched <age>". Unit-consistency fixes: the
Averages card showed the raw °C delta under °F (now a true delta
conversion, +5 °C = +9 °F) and derived heat/cold alerts baked °C
regardless of the toggle (now formatted in the chosen unit at
fetch time, like wind/precip alert text). Copied summary gains
heat index/wind chill/wet-bulb, Beaufort, pressure trend,
daylight/solar noon, precipitation outlook, UV/AQI categories
and fetched age. Pinning: File > Pin/Unpin Place, Ctrl+Shift+P,
P on a focused card, or the hover star; pinned places float to
the sidebar top in stable order (selection follows, reorder
cannot cross the pin boundary, hand-edited stores are repaired
on load), persisted in places.json — pure logic in
`src/placeorder.*`, harness now 68 checks; summary harness 74.
Still missing: official alerts outside the US, moonrise/moonset
(no source), polar day/night daylight (sunrise/sunset strings
cannot express it, so nothing is shown rather than invented).

Astro + hourly outlooks (Dec 19, 2026): new pure module
`src/astro.*` (harness `tests/run-astro-test.sh`) computes, for the
place-local day from coordinates + UTC offset only (NOAA solar
series, Meeus truncated lunar series, ~minute accuracy, labelled
computed/approx in the UI): civil/nautical/astronomical twilight,
golden hour (sun -4..+6 deg) and blue hour (-6..-4 deg) ranges,
solar noon, daylight minutes, polar day/night (Tromso-verified:
sun never rises/sets, midday civil twilight still shown) and
white-night classification (civil/nautical/astronomical twilight
all night, e.g. Reykjavik/London solstice), plus moon phase name,
illumination, age, approximate distance, moonrise/moonset (absent
when the moon does not rise/set that day, with an honest
stays-up/stays-down note), and approximate next full/new moon
dates. This closes the moonrise/moonset and polar gaps the
previous update listed; official alerts outside the US remain
missing (no source). Hourly fetch now also carries `uv_index`,
wind speed/direction, gusts, dew point and visibility per hour;
derived outlooks (in `src/derived.*`) add the UV peak +
sun-protection window (UV 3+ first/last hour), next-24 h
temperature/feels extremes, peak gust with time + compass, fog
risk (forecast visibility + dew-point spread), frost risk and
rain-start (first likely hour), all absent when the API omitted
the field. New derived advisories (labelled derived, not
official, advisory severity so they never notify): frost
expected, fog expected, rain likely soon. Pollen from the
existing air-quality call (CAMS hourly alder/birch/grass/
mugwort/olive/ragweed, Europe only): dominant type + grains/m3
band shown when reported, "not reported here" elsewhere — never
"none" outside coverage. UI: next-24 h temperature/feels chart
with gust bars (Accessible summary), saved-places comparison
panel (2+ forecasts, delta vs selected), TWILIGHT, GOLDEN/BLUE
HOUR, POLLEN and NEXT 24 HOURS cards, moon card with rise/set,
polar state in the sun card, UV protection window, peak gust,
fog/frost/rain-start in their cards. Copied summary gains Sky /
Moon / Outlook lines with computed/derived labelling.

Depth batch 2 (Dec 19, 2026): second derived/outlook layer in
`src/derived.*` (harness now 224 checks; summary 101) plus real
new Open-Meteo fields — current rain/showers/snowfall +
surface_pressure; hourly rain/showers/snowfall, cloud cover
(total + low/mid/high layers), pressure, freezing-level height,
CAPE and shortwave radiation; daily apparent hi/lo, mean temp,
daylight/sunshine duration, rain/showers sums, precipitation
hours, dominant wind direction, ET0, and the previously
fetched-but-unstored daily gust max + snowfall sum. Every new
hourly/daily key is present only when the API reported it.
Derived: Canadian humidex + ECCC category, vapour-pressure
deficit, frost point, gust factor/gustiness, density altitude
(surface pressure), diurnal range, sunshine fraction of
daylight, European AQI band, CAPE instability category, cloud
layer dominance, moon-distance word, ET0 demand word, dominant
pollutant by ratio to WHO guideline values (labelled derived —
averaging periods differ, not an official index), temperature
trend (3 h/6 h), humidity/pressure/cloud 24 h ranges, precip
type totals (rain/showers/snow + dominant type), CAPE peak,
freezing-level range vs the place's elevation, solar radiation
peak/total, best two-hour outdoor window and clothing guidance
(both transparent heuristics, labelled derived), week
windiest/sunniest day + snow total + mean diurnal range,
tomorrow-vs-today high/low deltas. Air-quality call also
fetches ozone/NO2/SO2/CO/dust and stamps the day's peak
dominant pollen. New derived advisories (advisory severity,
never notify): oppressive humidex (>= 40) and strong CAPE
(>= 2500 J/kg) with thunderstorms forecast. UI: six new cards
(BEST OUTDOOR WINDOW, WHAT TO WEAR, AIR POLLUTANTS, SUNSHINE &
SOLAR, STORM ENERGY (CAPE), FREEZING LEVEL) and enriched
feels/wind/humidity/precip/pressure/cloud/moon/twilight/
golden-blue/pollen/next-24/averages/comfort/10-day cards
(nautical twilight, blue-morning, moon distance + next full
moon and pollen peak were computed/stored but unshown);
hourly strip is keyboard-scrollable (Tab + Left/Right, focus
ring) with per-hour Accessible text, daily rows announce
sunshine/snow/gusts, comparison rows announce feels/humidity/
UV; File > Refresh Place + Ctrl+R refreshes the selected place
only. Copied summary gains humidex, VPD, frost point, diurnal
swing, European AQI, main pollutant, precip type/snow,
nautical twilight, sunshine fraction, moon distance/next
full/new, pollen peak, trend, outdoor window, clothing, CAPE,
radiation and cloud-layer lines. Verified: derived (224) +
summary (101) + units (87) + astro (46) + maptiles (47) +
placeorder (68) harnesses, backend.cpp syntax vs Qt 6 headers
(-Wall -Wextra clean), qmllint parses with only the
pre-existing unresolved GlassUI/GlassWeather module warnings
(no import path in this worktree). Still missing: official
alerts outside the US (no source); full app build, offscreen
smoke and live-session checks of the new cards/fields (real
Open-Meteo responses for CAPE/freezing/radiation/gases, CAMS
pollen peak) still owed.

Depth batch 3 (Dec 19, 2026): third derived layer in
`src/derived.*` — activity/health heuristics (transparent,
labelled derived heuristic in UI + summary; unknown optional
inputs unpenalised, missing core inputs stay absent, never
zero-filled): running comfort (feels/humidity/wind/rain chance/
UV), cycling comfort (wind/gusts penalised harder), laundry
drying index (vapour-pressure deficit + breeze + sun − rain
chance), stargazing tonight (mean night-hour cloud, humidity,
fog visibility, moon illumination; absent with <2 night cloud
hours), driving-conditions word (visibility/precipitation/
gusts/WMO code), gardening advice (frost/heat/watering from
today+tomorrow hi/lo, ET0, precipitation), heat-health band
(NWS heat-index bands) and cold-stress band (frostbite-risk
wording) from heat index / wind chill when they apply else
feels-like, named wind-chill band, relative-humidity comfort
band, pressure rate (hPa/h from the 3 h tendency, shown in the
pressure card), rough fair-skin UV burn-time estimate at peak
UV (~200/UVI minutes, labelled rough), sunrise/sunset countdown
in the sun card (place-local, ticks each minute), moon
illumination trend (%/day, approx) in the moon card, rain-stop
timing (first known-dry hour when it is raining now) and
longest known-dry window (unknown hours break the run, never
assumed dry), early-morning (03:00–08:00) dew/frost outlook,
coming-weekend outlook (first Sat+Sun in the daily list: mean
hi/lo, peak chance, total precip, dry/mixed/wet word),
daylight change tomorrow (± minutes), and today's warm rank
among the forecast days. UI: seven new cards (RUNNING &
CYCLING, LAUNDRY & GARDEN, STARGAZING TONIGHT, DRIVING, HEALTH
& HUMIDITY, RAIN TIMING, WEEKEND). Export: File ▸ Copy Summary
as Markdown / Ctrl+Shift+M copies the same summary as Markdown
(heading + bullets + italic provenance footer, no facts added
or dropped; `summaryMarkdown` in `src/summary.*`), and
Ctrl+1..9 select a saved place by sidebar position. Copied
summary gains activity, driving/garden, health (non-low only),
rain-timing, weekend, warm-rank, humidity-band, pressure-rate,
daylight-change and moon-trend lines. Packaging pkgrel 11
(.SRCINFO resynced — it lagged at 9 vs PKGBUILD 10). Verified:
derived + summary harnesses extended for every new function
(counts in the change report), other harnesses rerun,
backend.cpp syntax vs Qt 6 headers, qmllint parse. Still
missing: official alerts outside the US (no source); full app
build, offscreen smoke and live-session checks of the new
cards/shortcuts still owed.

Depth batch 4 (Dec 19, 2026): fourth derived layer in
`src/derived.*` (same honesty rule: absent inputs stay absent,
heuristics labelled derived, forecast extremes are within this
forecast only, never records/climatology): feels-like breakdown
(delta vs actual + humidity/wind explanation), 24 h wind-direction
distribution (dominant sector + share), precipitation-type
timeline (rain/showers/snow segments from reported hourly fields),
snow & ice outlook (new hourly `snow_depth` fetch, m→cm; icy/
freezing hours from WMO codes + wet sub-zero hours), thunderstorm
risk (CAPE peak + thunder codes + precip, labelled derived; CAPE
named only when reported), refined fog outlook (low-visibility /
dense-fog hours from forecast visibility), US-AQI health advice
bands, refined UV outlook (hours at UV 3+/6+/8+ + longest 3+
stretch), today-vs-rest-of-forecast temperature anomaly,
forecast extremes (warmest/coldest/wettest day in-window),
morning/evening commute windows (07–09 / 17–19 place-local:
mean temp, peak precip chance, gusts), pet-care and plant-care
hints (labelled heuristic; plant from hi/lo, ET0, precip), rough
solar yield estimate (~0.80 × forecast radiation, kWh per kWp),
clothing-layers heuristic and umbrella advice (gust-aware).
Comparison rows gain a feels-like delta vs the selected place.
UI: twelve new cards (WHY IT FEELS LIKE THAT, WIND DIRECTION
(24 H), PRECIPITATION TIMELINE, SNOW & ICE, THUNDERSTORM RISK,
FOG & VISIBILITY (24 H), AIR & UV ADVICE, FORECAST CONTEXT,
COMMUTE, PETS & PLANTS, SOLAR ESTIMATE, LAYERS & UMBRELLA) plus
a YOUR NOTE card when a note exists. Place notes: File ▸ Edit
Place Note… saves a user note per place (trimmed, 200-char cap,
persisted in places.json beside the nickname, empty clears),
shown in the UI and labelled "Your note" in copied summaries —
never presented as weather data. Export: File ▸ Copy Hourly
Table as CSV (Ctrl+Shift+E) / as Markdown (Ctrl+Shift+T) copy
the next-24 h table (`hourlyCsv`/`hourlyMarkdownTable` in
`src/summary.*`; only reported fields written, empty cells
otherwise, temperature columns follow the °C/°F toggle).
Copied summary gains feels/clothing, next-24 h detail, health,
forecast-context, commute, home & pets and note lines.
Packaging pkgrel 14 (.SRCINFO resynced). Still missing:
official alerts outside the US (no source); full app build,
offscreen smoke and live-session checks of the new
cards/fields (real Open-Meteo `snow_depth` responses) still owed.

Current location fix (Dec 23, 2026, Pratik: not fetching, showing
error; sidebar icon everything): root cause was GeoClue2-only
location with a 30 s wait and raw technical error text — in a VM
(no Wi-Fi scan; the Mozilla location service GeoClue relied on is
gone) it could never produce a fix, so every tap ended in a
"GeoClue2 ..." error. Now: cached current-location place is
selected instantly on tap, the system fix is tried first with a
9 s bound, and any system failure (no service/source, refusal,
timeout, unusable fix) falls through to an approximate location
from the internet connection (ipwho.is, then ipapi.co; keyless),
labelled "Approximate" in the sidebar row, region line, hero and
note — never passed off as precise, city search offered when it
is wrong. Permission refusal is named in plain language. Only
when both routes fail is a note shown, plain-language, with any
last-known place kept on screen. Policy/parsing/notes are pure in
src/location.* (harness tests/run-location-test.sh, 100 checks;
guards tests/run-location-guards.py). Sidebar: the Current
Location row is now always at the top of the sidebar (it vanished
once any place existed, leaving no location button anywhere),
with the new shared filled location-arrow glyph
(assets/system-icons/mactahoe/location.svg, mac location.fill
grammar; the old globe ring read as a web button), city +
Approximate/Last known subtitle and a refresh glyph; the
current-location place card carries the arrow beside its name,
like macOS. geoclue is a hard package depend now (was
optdepends). Packaging: glass-weather pkgrel 32, glass-ui
pkgrel 95 (new glyph), .SRCINFO resynced.
