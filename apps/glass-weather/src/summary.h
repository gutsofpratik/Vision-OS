#pragma once
#include "units.h"
#include <QString>
#include <QVariantMap>

// Plain-text weather summary for the clipboard ("Copy Weather
// Summary"), kept pure (no QObject/network/clipboard) so the harness
// in tests/ can exercise it directly, like placeorder. The backend
// owns the actual QClipboard write; this only formats a place map
// exactly as the backend stores it (metric values, see backend.cpp).
//
// Honesty rules, same as the UI: a place with no successful fetch
// yields an empty string (never invented weather), optional fields
// the API omitted are left out rather than shown as zeros, a stale
// snapshot is labelled stale with its fetch time, and alerts keep
// their official/derived labelling and source.
namespace weathersummary {

// Multi-line summary for `place` in the user's units, or an empty
// string when the place has no forecast data to summarise. Wind,
// pressure, precipitation and visibility follow their own unit
// choices (src/units.*), independent of the temperature toggle,
// exactly as on screen.
QString summaryText(const QVariantMap& place, bool fahrenheit,
                    weatherunits::WindUnit windUnit,
                    weatherunits::PressureUnit pressureUnit,
                    weatherunits::PrecipUnit precipUnit,
                    weatherunits::DistanceUnit distanceUnit,
                    qint64 nowEpoch = 0);
// Pre-units form: wind chained to °F (mph) / °C (km/h), pressure
// hPa, precipitation mm, visibility km — kept for callers that
// have no stored unit choice.
QString summaryText(const QVariantMap& place, bool fahrenheit);
// The same summary as Markdown (heading, bullets, italic
// provenance footer) for notes/chat apps; empty exactly when
// summaryText is empty. No facts are added or dropped.
QString summaryMarkdown(const QVariantMap& place, bool fahrenheit,
                        weatherunits::WindUnit windUnit,
                        weatherunits::PressureUnit pressureUnit,
                        weatherunits::PrecipUnit precipUnit,
                        weatherunits::DistanceUnit distanceUnit,
                        qint64 nowEpoch = 0);


// Hourly forecast table export (next-24 h list as stored): CSV with
// header, or a Markdown table. Only fields present in an hour are
// written (empty cell otherwise, never zero-filled); empty string
// when the place has no hourly forecast. Metric columns are named
// as such; temperature columns follow the °C/°F toggle.
QString hourlyCsv(const QVariantMap& place, bool fahrenheit);
QString hourlyMarkdownTable(const QVariantMap& place, bool fahrenheit);

} // namespace weathersummary
