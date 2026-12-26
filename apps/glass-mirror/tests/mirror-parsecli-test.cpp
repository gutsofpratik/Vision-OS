// Backend batch733: kdeconnect-cli status phrases are negated
// in place -- "(paired but not reachable)" and "(not paired)"
// both contain the positive substring, so parseCli read an
// offline paired phone as reachable/Connected and a nearby
// unpaired stranger as paired. Real MirrorBackend against a
// fake kdeconnect-cli (GLASS_MIRROR_KDECONNECT_CLI fixture).
#include "backend.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", name);
    if (!ok) ++failures;
}
static QVariantMap byId(const MirrorBackend& b, const QString& id) {
    for (const QVariant& v : b.devices())
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    return {};
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    MirrorBackend b;
    QElapsedTimer t; t.start();
    while ((b.scanning() || b.devices().isEmpty()) && t.elapsed() < 10000) {
        QEventLoop loop;
        QTimer::singleShot(50, &loop, &QEventLoop::quit);
        loop.exec();
    }
    check("three devices listed", b.devices().size() == 3);
    const QVariantMap pixel = byId(b, QStringLiteral("pixel1"));
    check("paired and reachable stays both",
          pixel.value(QStringLiteral("paired")).toBool()
              && pixel.value(QStringLiteral("reachable")).toBool());
    const QVariantMap old = byId(b, QStringLiteral("oldphone2"));
    check("paired but not reachable: paired kept",
          old.value(QStringLiteral("paired")).toBool());
    check("paired but not reachable: NOT reachable",
          !old.value(QStringLiteral("reachable")).toBool());
    const QVariantMap stranger = byId(b, QStringLiteral("stranger3"));
    check("not paired: NOT paired",
          !stranger.value(QStringLiteral("paired")).toBool());
    check("not paired but in --list-available: reachable",
          stranger.value(QStringLiteral("reachable")).toBool());
    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
