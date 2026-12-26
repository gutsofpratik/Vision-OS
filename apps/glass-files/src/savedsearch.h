#pragma once
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QList>
#include <QString>
#include <QStringList>

// Saved searches (Finder smart folders): named, persisted criteria
// evaluated live against a scope folder every time the search is
// opened — nothing is indexed or cached, so results are always the
// files that match right now. This module is pure logic (criteria
// validation, kind categories, matching, JSON persistence shape) so
// it can be harness-tested without a window; FilesModel owns the
// QSettings storage, the directory walk and the xattr tag reads.
//
// Honest limits, by design: name matching is folded tokens
// (batch939: diacritic/case-folded, every whitespace token must
// appear; no content search — there is no Spotlight index), kind
// is by filename extension (the same table the Kind column uses),
// a minimum size excludes folders (their recursive size is not
// computed), and symlinked folders are listed but not descended
// into (no cycles, no escaping the scope).
namespace SavedSearch {

struct Criteria {
    QString name;            // sidebar label, unique case-insensitively
    QString scope;           // absolute folder the search runs in
    QString query;           // name contains (case-insensitive), "" = any
    QString kind;            // "" any, else a kindCategory() value
    int modifiedDays = 0;    // 0 = any time, else modified within N days
    qint64 minSizeBytes = 0; // 0 = any size (folders never match > 0)
    QString tag;             // exact Glass tag (xattr), "" = any
    bool recursive = true;   // include subfolders of the scope
};

// The kind categories the sheet offers. "" is not a category: it
// means "any kind" in Criteria::kind.
QStringList kindCategories();
// Category of one item: folder/image/document/audio/video/archive/
// code/other. Extension-based, matching kindOf()'s table in
// filesmodel.cpp (documents fold in PDF/text/spreadsheet/
// presentation, which Finder also groups under Documents).
QString kindCategory(const QFileInfo& fi);

// Trims fields and validates. Returns false with a user-facing
// reason in *error (when given) for: empty or "/"-containing name,
// empty scope, unknown kind, negative/absurd modifiedDays or
// minSizeBytes, or no criterion at all (a search that matches
// everything in the folder is just the folder).
bool sanitize(Criteria* c, QString* error = nullptr);

// Does one item match? `tags` is the item's real tag list (read by
// the caller from the xattr; only consulted when criteria.tag is
// set). `now` is injected so date boundaries are testable; an item
// modified in the future (clock skew) counts as recent.
bool matches(const QFileInfo& fi, const Criteria& c,
             const QDateTime& now, const QStringList& tags);

// Batch939: does a file name match a search/filter query? Both
// sides are case/diacritic-folded and every whitespace token of
// the query must appear in the name, in any order ("cafe" finds
// "Café budget.pdf", "2026 report" finds "Report 2026.pdf").
// An empty query matches everything; a query that folds to
// nothing (only combining marks) matches nothing. FilesModel's
// live filter uses this too, so filter and saved search agree.
bool nameMatchesQuery(const QString& name, const QString& query);

// One-line human summary for the path bar / sheet, e.g.
// "Images · modified in the last 7 days · at least 10 MB · in
// ~/Pictures (including subfolders)". Scope is shortened to ~ when
// under the home folder.
QString summary(const Criteria& c);

// Persistence shape: a JSON array of objects. fromJson never
// trusts stored data — entries that fail sanitize(), duplicate a
// name (case-insensitive) or are not objects are dropped, so a
// hand-edited settings file cannot crash or confuse the sidebar.
QJsonArray toJson(const QList<Criteria>& list);
QList<Criteria> fromJson(const QJsonArray& array);

} // namespace SavedSearch
