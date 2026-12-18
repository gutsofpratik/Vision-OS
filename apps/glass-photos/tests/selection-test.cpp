// Standalone harness for src/selection.cpp: the grid's
// multi-selection rules (toggle / shift-range / union / prune)
// and the batch-favourite bookkeeping, including the stale and
// duplicate inputs a real grid can hand it.
#include "selection.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(const char* what, const QStringList& got,
                   const QStringList& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got [%s] want [%s]\n", what,
                    qPrintable(got.join(QStringLiteral(","))),
                    qPrintable(want.join(QStringLiteral(","))));
    }
}
static void expectTrue(const char* what, bool cond) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectInt(const char* what, int got, int want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %d want %d\n", what, got, want);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace GlassSelection;
    const QStringList vis{QStringLiteral("a"), QStringLiteral("b"),
                          QStringLiteral("c"), QStringLiteral("d"),
                          QStringLiteral("e")};

    // dedupe: empties and repeats dropped, order kept.
    expect("dedupe", dedupe({QStringLiteral("b"), QString(),
                             QStringLiteral("a"), QStringLiteral("b")}),
           {QStringLiteral("b"), QStringLiteral("a")});
    expect("dedupe empty", dedupe({}), {});

    // toggle: append, remove, re-append at the end; empty is a no-op.
    expect("toggle add", toggle({QStringLiteral("a")},
                                QStringLiteral("c")),
           {QStringLiteral("a"), QStringLiteral("c")});
    expect("toggle remove", toggle(vis, QStringLiteral("c")),
           {QStringLiteral("a"), QStringLiteral("b"),
            QStringLiteral("d"), QStringLiteral("e")});
    expect("toggle empty path", toggle(vis, QString()), vis);
    expect("toggle normalises input",
           toggle({QStringLiteral("a"), QStringLiteral("a")},
                  QStringLiteral("b")),
           {QStringLiteral("a"), QStringLiteral("b")});

    // range: forward, backward (visible order either way), single,
    // missing anchor degrades to target, invisible target is empty.
    expect("range forward",
           range(vis, QStringLiteral("b"), QStringLiteral("d")),
           {QStringLiteral("b"), QStringLiteral("c"),
            QStringLiteral("d")});
    expect("range backward",
           range(vis, QStringLiteral("d"), QStringLiteral("b")),
           {QStringLiteral("b"), QStringLiteral("c"),
            QStringLiteral("d")});
    expect("range same", range(vis, QStringLiteral("c"),
                               QStringLiteral("c")),
           {QStringLiteral("c")});
    expect("range whole", range(vis, QStringLiteral("a"),
                                QStringLiteral("e")), vis);
    expect("range no anchor", range(vis, QString(),
                                    QStringLiteral("c")),
           {QStringLiteral("c")});
    expect("range stale anchor",
           range(vis, QStringLiteral("gone"), QStringLiteral("c")),
           {QStringLiteral("c")});
    expect("range invisible target",
           range(vis, QStringLiteral("a"), QStringLiteral("gone")),
           {});
    expect("range dup visible",
           range({QStringLiteral("a"), QStringLiteral("a"),
                  QStringLiteral("b")},
                 QStringLiteral("a"), QStringLiteral("b")),
           {QStringLiteral("a"), QStringLiteral("b")});

    // unite (Cmd+Shift): existing first, new members appended once.
    expect("unite", unite({QStringLiteral("e"), QStringLiteral("b")},
                          {QStringLiteral("b"), QStringLiteral("c"),
                           QStringLiteral("d")}),
           {QStringLiteral("e"), QStringLiteral("b"),
            QStringLiteral("c"), QStringLiteral("d")});
    expect("unite empty extra", unite(vis, {}), vis);

    // prune: search/album narrowing and batch-trash survivors.
    expect("prune", prune(vis, {QStringLiteral("b"),
                                QStringLiteral("d")}),
           {QStringLiteral("b"), QStringLiteral("d")});
    expect("prune all gone", prune(vis, {}), {});
    expect("prune keeps selection order",
           prune({QStringLiteral("e"), QStringLiteral("a")}, vis),
           {QStringLiteral("e"), QStringLiteral("a")});

    // Batch favourites: only real changes counted, duplicates in
    // the input counted once, unfavourite of a non-favourite is
    // "unchanged", never a claimed change.
    const QStringList favs{QStringLiteral("a"), QStringLiteral("c")};
    const auto add = setFavourites(
        favs, {QStringLiteral("a"), QStringLiteral("b"),
               QStringLiteral("b"), QStringLiteral("d")}, true);
    expect("fav add list", add.favourites,
           {QStringLiteral("a"), QStringLiteral("c"),
            QStringLiteral("b"), QStringLiteral("d")});
    expectInt("fav add changed", add.changed, 2);
    expectInt("fav add unchanged", add.unchanged, 1);
    const auto remove = setFavourites(
        favs, {QStringLiteral("a"), QStringLiteral("b")}, false);
    expect("fav remove list", remove.favourites,
           {QStringLiteral("c")});
    expectInt("fav remove changed", remove.changed, 1);
    expectInt("fav remove unchanged", remove.unchanged, 1);
    const auto none = setFavourites(favs, {}, true);
    expect("fav empty input", none.favourites, favs);
    expectInt("fav empty changed", none.changed, 0);

    // allFavourites drives the menu label; empty is not "all".
    expectTrue("all fav yes",
               allFavourites(favs, {QStringLiteral("a"),
                                    QStringLiteral("c")}));
    expectTrue("all fav mixed",
               !allFavourites(favs, {QStringLiteral("a"),
                                     QStringLiteral("b")}));
    expectTrue("all fav empty selection", !allFavourites(favs, {}));
    expectTrue("all fav dup input",
               allFavourites(favs, {QStringLiteral("a"),
                                    QStringLiteral("a")}));

    std::printf("%s: %d/%d checks passed\n",
                failures ? "FAIL" : "PASS", checks - failures, checks);
    return failures ? 1 : 0;
}
