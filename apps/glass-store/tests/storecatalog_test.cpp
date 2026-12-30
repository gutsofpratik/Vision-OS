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
    return 0;
}
