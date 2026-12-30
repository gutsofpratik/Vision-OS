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
inline QVariantList parse(const QByteArray& data) {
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
    return rows;
}
} // namespace StoreCatalog
