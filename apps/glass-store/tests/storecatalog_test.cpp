#include "storecatalog.h"

int main() {
    const QByteArray valid = R"({"schema":1,"apps":[{"package":"test-app","name":"Test",
        "summary":"Test program","categories":["Office"],"installed":true,
        "command":"untrusted","source":"other","url":"https://invalid.example"}]})";
    auto rows = StoreCatalog::parse(valid);
    if (rows.size() != 1) return 1;
    const auto row = rows.front().toMap();
    if (row.value("source") != "Arch" || row.value("appId") != "test-app" ||
        row.value("installed").toBool() || row.contains("command") || row.contains("url"))
        return 2;
    for (const auto* invalid : {"--help", "../bin", "a b", "tool;other", ""})
        if (!StoreCatalog::parse(QByteArray(valid).replace("test-app", invalid)).isEmpty())
            return 3;
    if (!StoreCatalog::parse(QByteArray(valid).replace("schema", "unknown")).isEmpty() ||
        !StoreCatalog::parse(valid + QByteArray(StoreCatalog::maxBytes, ' ')).isEmpty() ||
        !StoreCatalog::parse(valid.left(60)).isEmpty()) return 4;
    const auto object = QJsonDocument::fromJson(valid).object()["apps"].toArray().first();
    QJsonDocument duplicate(QJsonObject{{"schema", 1}, {"apps", QJsonArray{object, object}}});
    if (!StoreCatalog::parse(duplicate.toJson()).isEmpty()) return 5;
    auto catalog = QJsonDocument::fromJson(valid).object();
    const QJsonArray index{QJsonArray{"ripgrep", "Text search", "extra", "15.0"}};
    catalog["packages"] = index;
    QJsonArray parsed;
    if (StoreCatalog::parse(QJsonDocument(catalog).toJson(), &parsed).isEmpty()
        || parsed != index || StoreCatalog::search(parsed, "TEXT search").size() != 1
        || !StoreCatalog::search(parsed, "missing").isEmpty()) return 6;
    catalog["packages"] = QJsonArray{QJsonArray{"--config", "", "unknown", "1"}};
    if (!StoreCatalog::parse(QJsonDocument(catalog).toJson(), &parsed).isEmpty()
        || parsed != index) return 7;
    catalog.remove("packages");
    catalog["page"] = 0;
    catalog["total"] = 1;
    catalog["revision"] = QString(64, 'a');
    auto page = [&]() { return StoreCatalog::parsePage(QJsonDocument(catalog).toJson(), 0); };
    if (page().rows != rows || page().total != 1) return 8;
    if (!StoreCatalog::parsePage(QJsonDocument(catalog).toJson(), 1).rows.isEmpty()) return 9;
    catalog["total"] = 20001;
    if (!page().rows.isEmpty()) return 10;
    catalog["total"] = 49;
    if (!page().rows.isEmpty()) return 11;
    catalog["page"] = 1;
    if (StoreCatalog::parsePage(QJsonDocument(catalog).toJson(), 1).rows != rows) return 12;
    catalog["revision"] = "bad";
    if (!StoreCatalog::parsePage(QJsonDocument(catalog).toJson(), 1).rows.isEmpty()) return 13;
    return 0;
}
