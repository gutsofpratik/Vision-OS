#pragma once
#include <QStringList>

class QSettings;

// Column chooser state for the five Activity Monitor tabs (macOS
// grammar: right-click a column header, checkmarks toggle columns).
// This unit owns the catalog of column keys per tab, the defaults
// (exactly the columns each tab shipped with), the locked first
// column (Process Name / Interface — never hideable, as on macOS),
// and persistence. Labels/widths stay in QML; keys are the contract.
//
// Persistence is QSettings (organisation/application set in main.cpp),
// one key per tab: "columns/<tab>" holding the visible key list.
// Stored values are never trusted: sanitize() drops unknown keys and
// duplicates, re-adds the locked column, and returns catalog order,
// so a hand-edited or stale settings file cannot break the table.
namespace monitorcolumns {

// Tab ids in segmented-control order.
QStringList tabs();
// Every column key the tab can show, in display order.
QStringList catalog(const QString& tab);
// Columns shown before the user changes anything (subset of catalog).
QStringList defaults(const QString& tab);
// The always-visible first column key, or "" for an unknown tab.
QString lockedKey(const QString& tab);
bool isKnownTab(const QString& tab);
bool isKnownColumn(const QString& tab, const QString& key);

// Canonical form of a proposed visible set: known keys only, no
// duplicates, locked column present, catalog order. An empty result
// is impossible for a known tab (the locked column survives).
QStringList sanitize(const QString& tab, const QStringList& keys);

// Toggle one column. Returns the new visible set, or an empty list
// when the toggle is refused (unknown tab/column, or the locked
// column). Hiding every optional column is allowed.
QStringList toggled(const QString& tab, const QStringList& current,
                    const QString& key);

// Load/save the visible set for one tab. load() returns defaults
// when nothing is stored; a stored list is sanitized. save() stores
// the sanitized list (an explicit all-hidden choice round-trips as
// just the locked column, distinct from "never chosen").
QStringList load(QSettings& settings, const QString& tab);
void save(QSettings& settings, const QString& tab, const QStringList& keys);
void clear(QSettings& settings, const QString& tab); // back to defaults

} // namespace monitorcolumns
