#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QVariantList>

namespace StoreCatalog {
constexpr qint64 maxBytes = 4 * 1024 * 1024;

// Project only the display fields. The feed cannot supply commands, URLs,
// a remote, privileges, an installed flag, or a choice of installer.
inline QVariantList parse(const QByteArray& data, QJsonArray* index = nullptr) {
    if (data.size() > maxBytes) return {};
    const auto root = QJsonDocument::fromJson(data).object();
    const auto apps = root.value("apps").toArray();
    if (root.value("schema").toInt() != 1 || apps.size() > 20000) return {};
    static const QRegularExpression package(QStringLiteral(R"(\A[a-z0-9][a-z0-9@+._-]{0,254}\z)"));
    QSet<QString> seen;
    QVariantList rows;
    for (const auto& value : apps) {
        const auto app = value.toObject();
        const auto id = app.value("package").toString();
        const auto name = app.value("name").toString().simplified();
        const auto summary = app.value("summary").toString().simplified();
        if (!package.match(id).hasMatch() || seen.contains(id) ||
            name.isEmpty() || name.size() > 320 || summary.isEmpty() ||
            summary.size() > 840 || !app.value("categories").isArray()) return {};
        seen.insert(id);
        QStringList categories;
        for (const auto& tag : app.value("categories").toArray()) {
            if (!tag.isString() || tag.toString().size() > 128 || categories.size() >= 32)
                return {};
            categories.append(tag.toString());
        }
        rows.append(QVariantMap{{"name", name}, {"appId", id}, {"source", "Arch"},
            {"lane", "Linux"}, {"score", -1}, {"remotes", ""}, {"version", ""},
            {"installable", true}, {"installed", false}, {"hasAppStream", true},
            {"description", summary}, {"summary", summary}, {"categories", categories}});
    }
    // Older v1 catalogues have only apps. Validate the whole optional
    // package index before swapping either live data set.
    const auto packages = root.value("packages");
    if (!packages.isUndefined() && !packages.isArray()) return {};
    const auto records = packages.toArray();
    if (records.size() > 40000 || rows.isEmpty()) return {};
    seen.clear();
    for (const auto& record : records) {
        const auto fields = record.toArray();
        const auto name = fields.at(0).toString();
        const auto repo = fields.at(2).toString();
        if (fields.size() != 4 || !package.match(name).hasMatch() || seen.contains(name)
                || !fields.at(1).isString() || fields.at(1).toString().size() > 440
                || (repo != "core" && repo != "extra" && repo != "multilib")
                || !fields.at(3).isString() || fields.at(3).toString().size() > 256)
            return {};
        seen.insert(name);
    }
    if (index) *index = records;
    return rows;
}

constexpr int pageSize = 48;
constexpr int maxPageBytes = 512 * 1024;
struct Page {
    QVariantList rows;
    int total = 0;
    QString revision;
};

inline Page parsePage(const QByteArray &data, int page) {
    if (page < 0 || page > 20000 / pageSize || data.size() > maxPageBytes) return {};
    const auto root = QJsonDocument::fromJson(data).object();
    const int total = root.value("total").toInt(-1);
    const auto revision = root.value("revision").toString();
    static const QRegularExpression version(QStringLiteral(R"(\A[a-f0-9]{64}\z)"));
    if (root.value("page").toInt(-1) != page || root.contains("packages")
        || total <= page * pageSize || total > 20000 || !version.match(revision).hasMatch()
        || root.value("apps").toArray().size() != qMin(pageSize, total - page * pageSize))
        return {};
    // Same allowlist and duplicate checks as the complete snapshot.
    return {parse(data), total, revision};
}

// Keep libraries and CLI tools searchable without adding them to Discover.
// Limit the initial matches and always retain an exact package-name match.
inline QVariantList search(const QJsonArray& records, const QString& query) {
    const auto terms = query.simplified().toLower().split(' ', Qt::SkipEmptyParts);
    if (terms.isEmpty() || terms.size() > 16) return {};
    QVariantList results;
    for (const auto& record : records) {
        const auto fields = record.toArray();
        const auto name = fields.at(0).toString();
        const bool exact = terms.size() == 1 && terms.first() == name;
        if (!exact && results.size() >= 100) continue;
        const auto description = fields.at(1).toString();
        bool match = true;
        for (const auto& term : terms)
            if (!name.contains(term) && !description.contains(term, Qt::CaseInsensitive)) {
                match = false;
                break;
            }
        if (!match) continue;
        QVariantMap row{{"name", name}, {"appId", name}, {"source", "Arch"},
            {"lane", "Linux"}, {"description", description}, {"summary", description},
            {"score", -1}, {"remotes", ""}, {"version", fields.at(3).toString()},
            {"installed", false}, {"installable", true}};
        if (exact) {
            if (results.size() >= 100) results.removeLast();
            results.prepend(row);
        } else results.append(row);
    }
    return results;
}
} // namespace StoreCatalog
