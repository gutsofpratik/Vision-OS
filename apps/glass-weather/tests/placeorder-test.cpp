// Harness for src/placeorder.* — reorder semantics and, critically,
// that the selection keeps pointing at the same place after a move
// (the sidebar highlight must not jump to a different city), plus
// no-op/out-of-range moves leaving everything untouched.
#include "placeorder.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <cstdio>
#include <climits>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}

// Places as the backend stores them: maps with at least a name.
static QVariantList places(std::initializer_list<const char*> names) {
    QVariantList out;
    for (const char* n : names)
        out << QVariantMap{{QStringLiteral("name"),
                            QString::fromLatin1(n)}};
    return out;
}
static QStringList names(const QVariantList& list) {
    QStringList out;
    for (const QVariant& v : list)
        out << v.toMap().value(QStringLiteral("name")).toString();
    return out;
}
static void checkOrder(const QVariantList& got,
                       std::initializer_list<const char*> want,
                       const char* what) {
    checks++;
    QStringList w;
    for (const char* n : want) w << QString::fromLatin1(n);
    if (names(got) != w) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %s\n", what,
                    qPrintable(names(got).join(QLatin1Char(','))),
                    qPrintable(w.join(QLatin1Char(','))));
    }
}
using namespace weatherplaces;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // canMove bounds (drives the dimmed end buttons / shortcuts).
    check(!canMove(0, 0, 1), "empty list cannot move");
    check(!canMove(1, 0, 1) && !canMove(1, 0, -1),
          "single place cannot move either way");
    check(!canMove(3, 0, -1), "first place cannot move up");
    check(canMove(3, 0, 1), "first place can move down");
    check(canMove(3, 2, -1), "last place can move up");
    check(!canMove(3, 2, 1), "last place cannot move down");
    check(!canMove(3, 1, 0), "zero delta is not a move");
    check(!canMove(3, -1, 1) && !canMove(3, 3, -1),
          "out-of-range index cannot move");
    // Extreme deltas (Q_INVOKABLE movePlaceBy forwards raw ints):
    // index+delta must not overflow signed int (UB) before the
    // bounds check can reject the move.
    check(!canMove(3, 2, INT_MAX), "INT_MAX delta cannot move");
    check(!canMove(3, 0, INT_MIN), "INT_MIN delta cannot move");
    check(!canMove(3, 1, INT_MAX) && !canMove(3, 1, INT_MIN),
          "extreme deltas from middle cannot move");

    // Adjacent moves (the UI's up/down buttons).
    {
        QVariantList p = places({"Pune", "Mumbai", "Bengaluru"});
        int sel = 1; // Mumbai selected, move it up
        check(movePlace(p, sel, 1, 0), "move up succeeds");
        checkOrder(p, {"Mumbai", "Pune", "Bengaluru"}, "order after up");
        check(sel == 0, "selection follows the moved place up");
    }
    {
        QVariantList p = places({"Pune", "Mumbai", "Bengaluru"});
        int sel = 1;
        check(movePlace(p, sel, 1, 2), "move down succeeds");
        checkOrder(p, {"Pune", "Bengaluru", "Mumbai"}, "order after down");
        check(sel == 2, "selection follows the moved place down");
    }

    // Moving a place that is NOT selected must not change which
    // place is selected, only its index.
    {
        QVariantList p = places({"A", "B", "C", "D"});
        int sel = 2; // C; move A past it
        check(movePlace(p, sel, 0, 3), "long move down succeeds");
        checkOrder(p, {"B", "C", "D", "A"}, "order after long down");
        check(sel == 1 && names(p).at(sel) == QStringLiteral("C"),
              "selection still on C after A moved past it");
    }
    {
        QVariantList p = places({"A", "B", "C", "D"});
        int sel = 1; // B; move D before it
        check(movePlace(p, sel, 3, 0), "long move up succeeds");
        checkOrder(p, {"D", "A", "B", "C"}, "order after long up");
        check(sel == 2 && names(p).at(sel) == QStringLiteral("B"),
              "selection still on B after D moved before it");
    }
    {
        QVariantList p = places({"A", "B", "C", "D"});
        int sel = 3; // D; move within the range before it
        check(movePlace(p, sel, 0, 1), "move before selection succeeds");
        checkOrder(p, {"B", "A", "C", "D"}, "order, selection untouched");
        check(sel == 3, "selection index unchanged when move is before it");
    }
    {
        QVariantList p = places({"A", "B", "C", "D"});
        int sel = 0; // A; move within the range after it
        check(movePlace(p, sel, 3, 1), "move after selection succeeds");
        checkOrder(p, {"A", "D", "B", "C"}, "order, head selection kept");
        check(sel == 0, "selection index unchanged when move is after it");
    }

    // Round trip: up then down restores order and selection.
    {
        QVariantList p = places({"A", "B", "C"});
        int sel = 2;
        movePlace(p, sel, 2, 1);
        movePlace(p, sel, 1, 2);
        checkOrder(p, {"A", "B", "C"}, "up-then-down restores order");
        check(sel == 2, "up-then-down restores selection");
    }

    // No-op and invalid moves change nothing (backend relies on the
    // false return to skip save/changed).
    {
        QVariantList p = places({"A", "B"});
        int sel = 1;
        check(!movePlace(p, sel, 1, 1), "same-index move is a no-op");
        check(!movePlace(p, sel, -1, 0), "negative from rejected");
        check(!movePlace(p, sel, 0, 2), "to past end rejected");
        check(!movePlace(p, sel, 5, 0), "from past end rejected");
        checkOrder(p, {"A", "B"}, "invalid moves leave order untouched");
        check(sel == 1, "invalid moves leave selection untouched");
    }
    {
        QVariantList p;
        int sel = 0;
        check(!movePlace(p, sel, 0, 0), "empty list move rejected");
    }

    // Place payloads move whole (forecast snapshot rides along).
    {
        QVariantList p = places({"A", "B"});
        QVariantMap b = p.at(1).toMap();
        b[QStringLiteral("temp")] = 31.5;
        p[1] = b;
        int sel = 0;
        movePlace(p, sel, 1, 0);
        check(p.at(0).toMap().value(QStringLiteral("temp")).toDouble()
                  == 31.5,
              "moved place keeps its forecast data");
    }

    // Nicknames: set/trim/cap/clear, geocoded name preserved,
    // displayName falls back, no-op and invalid rejected.
    {
        QVariantList p = places({"Pune", "Mumbai"});
        check(displayName(p.at(0).toMap()) == QStringLiteral("Pune"),
              "displayName is the geocoded name by default");
        check(renamePlace(p, 0, QStringLiteral("  Home  ")),
              "rename accepted");
        check(displayName(p.at(0).toMap()) == QStringLiteral("Home"),
              "nickname trimmed and shown");
        check(p.at(0).toMap().value(QStringLiteral("name")).toString()
                  == QStringLiteral("Pune"),
              "geocoded name preserved under nickname");
        check(!renamePlace(p, 0, QStringLiteral("Home")),
              "unchanged nickname is a no-op");
        check(!renamePlace(p, 5, QStringLiteral("X")),
              "out-of-range rename rejected");
        check(renamePlace(p, 1, QString(60, QLatin1Char('x'))),
              "long nickname accepted");
        check(displayName(p.at(1).toMap()).size() == 40,
              "nickname capped at 40 characters");
        check(renamePlace(p, 0, QStringLiteral("   ")),
              "blank nickname clears");
        check(displayName(p.at(0).toMap()) == QStringLiteral("Pune")
                  && !p.at(0).toMap().contains(
                         QStringLiteral("nickname")),
              "cleared nickname falls back and key is removed");
        check(!renamePlace(p, 0, QString()),
              "clearing an absent nickname is a no-op");
    }

    // Nickname cleaning (backend batch1043): the 40-unit cap must
    // never split a surrogate pair or a base+combining-mark
    // grapheme, and control/bidi/invisible characters must not
    // reach the sidebar (or hide the geocoded name entirely).
    {
        QVariantList p = places({"Pune", "Mumbai"});
        const QString emoji = QString::fromUcs4(U"\U0001F600");
        check(renamePlace(p, 0, QString(39, QLatin1Char('a'))
                                    + emoji + QStringLiteral("tail")),
              "batch1043 emoji-at-cap rename accepted");
        check(p.at(0).toMap().value(QStringLiteral("nickname"))
                      .toString()
                  == QString(39, QLatin1Char('a')),
              "batch1043 cap drops emoji whole, no lone surrogate");
        check(renamePlace(p, 0, QString(38, QLatin1Char('a')) + emoji),
              "batch1043 emoji fitting exactly accepted");
        check(displayName(p.at(0).toMap())
                  == QString(38, QLatin1Char('a')) + emoji,
              "batch1043 emoji fitting exactly kept whole");
        check(renamePlace(p, 0, QString(39, QLatin1Char('a'))
                                    + QStringLiteral("e\u0301x")),
              "batch1043 combining-at-cap rename accepted");
        check(p.at(0).toMap().value(QStringLiteral("nickname"))
                      .toString()
                  == QString(39, QLatin1Char('a')),
              "batch1043 cap does not orphan combining mark");
        check(renamePlace(p, 0, QString(38, QLatin1Char('a'))
                                    + QStringLiteral("e\u0301")),
              "batch1043 combining fitting exactly accepted");
        check(displayName(p.at(0).toMap()).size() == 40,
              "batch1043 combining fitting exactly kept");
        check(renamePlace(p, 0, QString(39, QLatin1Char('a'))
                                    + QStringLiteral(" b")),
              "batch1043 space-at-cap rename accepted");
        check(p.at(0).toMap().value(QStringLiteral("nickname"))
                      .toString()
                  == QString(39, QLatin1Char('a')),
              "batch1043 cap leaves no trailing space");
        const QString family = QString::fromUcs4(U"\U0001F468\u200D\U0001F469");
        check(renamePlace(p, 0, QString(37, QLatin1Char('a')) + family),
              "batch1043 ZWJ-at-cap rename accepted");
        check(p.at(0).toMap().value(QStringLiteral("nickname"))
                      .toString()
                  == QString(37, QLatin1Char('a'))
                         + QString::fromUcs4(U"\U0001F468"),
              "batch1043 cap leaves no orphan ZWJ");
        check(renamePlace(p, 0,
                          QStringLiteral("Home\n\u202EEvil\u0007\u001B[31m")),
              "batch1043 control/bidi rename accepted");
        check(displayName(p.at(0).toMap())
                  == QStringLiteral("Home Evil[31m"),
              "batch1043 newline/control/bidi stripped");
        check(!renamePlace(p, 0,
                           QStringLiteral("Home\n\u202EEvil\u0007\u001B[31m")),
              "batch1043 cleaning idempotent, re-rename no-op");
        check(!renamePlace(p, 1, QStringLiteral("\u202E\u200B")),
              "batch1043 invisible-only rename is a clear no-op");
        check(!p.at(1).toMap().contains(QStringLiteral("nickname"))
                  && displayName(p.at(1).toMap())
                         == QStringLiteral("Mumbai"),
              "batch1043 invisible-only nickname does not hide name");
        QVariantMap stored = p.at(1).toMap();
        stored[QStringLiteral("nickname")]
            = QStringLiteral("\u202E\u200B");
        check(displayName(stored) == QStringLiteral("Mumbai"),
              "batch1043 stored invisible nickname falls back");
        stored[QStringLiteral("nickname")]
            = QStringLiteral("  Home\nTown  ");
        check(displayName(stored) == QStringLiteral("Home Town"),
              "batch1043 stored dirty nickname shown cleaned");
        check(renamePlace(p, 0, QString::fromUtf8("\xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7\xE0\xA4\xA4\xE0\xA5\x8D\xE0\xA4\xB0\xE0\xA4\xBF\xE0\xA4\xAF")),
              "batch1043 Indic nickname accepted");
        check(displayName(p.at(0).toMap())
                  == QString::fromUtf8("\xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7\xE0\xA4\xA4\xE0\xA5\x8D\xE0\xA4\xB0\xE0\xA4\xBF\xE0\xA4\xAF"),
              "batch1043 Indic combining marks preserved");
    }

    // Pinning: pinned places float to the top (stable), selection
    // follows, reorder cannot cross the pin boundary.
    {
        QVariantList p = places({"Pune", "Mumbai", "Bengaluru"});
        int sel = 2;               // Bengaluru selected
        check(setPinned(p, sel, 2, true), "pin Bengaluru");
        check(names(p) == QStringList{"Bengaluru", "Pune", "Mumbai"},
              "pinned floats to top, rest keep order");
        check(sel == 0, "selection follows pinned place");
        check(isPinned(p.at(0).toMap()), "pinned flag stored");
        check(!setPinned(p, sel, 0, true), "re-pin is a no-op");
        check(!setPinned(p, sel, 9, true), "pin out of range");
        check(!movePlace(p, sel, 0, 1),
              "pinned cannot move below unpinned");
        check(!movePlace(p, sel, 1, 0),
              "unpinned cannot move above pinned");
        check(movePlace(p, sel, 1, 2), "unpinned reorder still works");
        check(names(p) == QStringList{"Bengaluru", "Mumbai", "Pune"},
              "unpinned group reordered");
        check(setPinned(p, sel, 2, true), "pin Pune too");
        check(names(p) == QStringList{"Bengaluru", "Pune", "Mumbai"},
              "second pin joins pinned group in order");
        check(sel == 0, "selection still on Bengaluru");
        check(setPinned(p, sel, 0, false), "unpin Bengaluru");
        check(names(p) == QStringList{"Pune", "Bengaluru", "Mumbai"},
              "unpinned stays put among unpinned");
        check(sel == 1, "selection follows unpinned place");
        check(!p.at(1).toMap().contains(QStringLiteral("pinned")),
              "unpin removes the flag key");
        // Hand-edited interleaved store is repaired on load.
        QVariantList q = places({"Pune", "Mumbai", "Bengaluru"});
        QVariantMap mid = q.at(1).toMap();
        mid[QStringLiteral("pinned")] = true;
        q[1] = mid;
        int qsel = 0;
        check(applyPinOrder(q, qsel), "applyPinOrder repairs order");
        check(names(q) == QStringList{"Mumbai", "Pune", "Bengaluru"},
              "pinned first after repair");
        check(qsel == 1, "selection follows through repair");
        check(!applyPinOrder(q, qsel), "applyPinOrder idempotent");
    }

    std::printf("%s: %d checks, %d failures\n",
                failures ? "FAILED" : "OK", checks, failures);
    return failures ? 1 : 0;
}
