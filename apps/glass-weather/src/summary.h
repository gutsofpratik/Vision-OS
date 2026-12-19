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
// string when the place has no forecast data to summarise. Wind and
// pressure follow their own unit choices (src/units.*), independent
// of the temperature toggle, exactly as on screen.
QString summaryText(const QVariantMap& place, bool fahrenheit,
                    weatherunits::WindUnit windUnit,
                    weatherunits::PressureUnit pressureUnit);
// Pre-units form: wind chained to °F (mph) / °C (km/h), pressure
// hPa — kept for callers that have no stored unit choice.
QString summaryText(const QVariantMap& place, bool fahrenheit);

} // namespace weathersummary
