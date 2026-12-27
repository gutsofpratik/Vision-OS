// Harness for src/depth2.h: comment/quote toggles, numbering,
// align-equals, identifier cases, slugify, surround, escape
// suite, table/epoch/colour/maths converters, shuffle,
// collapse-spaces, sort-by-last-word, expand-selection,
// matching bracket, bracket balance, extraction, indentation,
// readability, spell-suggestion parsing, comment tokens.
// Invalid input must fail with a reason and change nothing.
#include "depth2.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth2;

static QString applied(const QString& text, const EditResult& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}
static EditResult op(const QString& text, const QString& name,
                     int s = 0, int e = 0, int arg = 0,
                     const QString& argText = QString()) {
    return applyDepth2(text, s, e, name, arg, argText);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString nl = QStringLiteral("\n");

    // Comment toggle: on (indent kept, blank untouched), then off.
    QString code = QStringLiteral("int a;\n  int b;\n\nint c;");
    auto r = op(code, QStringLiteral("comment-toggle"), 0, 0, 0,
                QStringLiteral("//"));
    check(r.ok && applied(code, r)
              == QStringLiteral("// int a;\n  // int b;\n\n// int c;"),
          "comment on");
    check(applied(applied(code, r),
                  op(applied(code, r),
                     QStringLiteral("comment-toggle"), 0, 0, 0,
                     QStringLiteral("//")))
              == code,
          "comment off round-trips");
    r = op(code, QStringLiteral("comment-toggle"), 0, 6, 0,
           QStringLiteral("#"));
    check(applied(code, r).startsWith(QStringLiteral("# int a;")),
          "comment selection scope");
    check(!op(code, QStringLiteral("comment-toggle")).ok,
          "comment without token refused");

    // Quote toggle.
    r = op(QStringLiteral("one\ntwo"), QStringLiteral("quote-toggle"));
    check(applied(QStringLiteral("one\ntwo"), r)
              == QStringLiteral("> one\n> two"),
          "quote on");
    check(applied(applied(QStringLiteral("one\ntwo"), r),
                  op(applied(QStringLiteral("one\ntwo"), r),
                     QStringLiteral("quote-toggle")))
              == QStringLiteral("one\ntwo"),
          "quote off round-trips");

    // Number / strip numbers.
    QString list = QStringLiteral("a\nb\nc");
    r = op(list, QStringLiteral("number-lines"));
    check(applied(list, r)
              == QStringLiteral("1. a\n2. b\n3. c"),
          "number lines");
    check(applied(applied(list, r),
                  op(applied(list, r),
                     QStringLiteral("strip-line-numbers")))
              == list,
          "strip numbers round-trips");
    r = op(QStringLiteral("10) x\n2. y"),
           QStringLiteral("strip-line-numbers"));
    check(applied(QStringLiteral("10) x\n2. y"), r)
              == QStringLiteral("x\ny"),
          "strip ) and . forms");

    // Align equals (== untouched, no-= lines untouched).
    QString assigns = QStringLiteral("a = 1\nlongname=2\nif (x == y)\nplain");
    r = op(assigns, QStringLiteral("align-equals"));
    check(applied(assigns, r)
              == QStringLiteral("a        = 1\nlongname = 2\n"
                                "if (x == y)\nplain"),
          "align equals column");

    // Compound/comparison/arrow operators are not assignments:
    // aligning on their '=' would split them ("> =", "+ =",
    // ": =", "= >") and corrupt the code. Such lines stay
    // untouched and do not widen the assignment column; a real
    // assignment later on the same line still aligns.
    QString ops = QStringLiteral(
        "a = 1\nlongname=2\nif (a >= b) go();\n"
        "count += 1\nx := 3\nfn => 4\nif (a != b) go();\n"
        "if (a <= b) { c = 5; }");
    r = op(ops, QStringLiteral("align-equals"));
    check(applied(ops, r)
              == QStringLiteral(
                     "a               = 1\nlongname        = 2\n"
                     "if (a >= b) go();\ncount += 1\nx := 3\n"
                     "fn => 4\nif (a != b) go();\n"
                     "if (a <= b) { c = 5; }"),
          "align equals leaves compound operators whole");
    QString onlyOps = QStringLiteral("a >= b\nc += 1\nd => e");
    r = op(onlyOps, QStringLiteral("align-equals"));
    check(applied(onlyOps, r) == onlyOps,
          "align equals with no assignment changes nothing");

    // Shuffle is a permutation and seed-deterministic.
    QString many = QStringLiteral("1\n2\n3\n4\n5\n6\n7\n8");
    auto sh1 = op(many, QStringLiteral("shuffle-lines"), 0, 0, 42);
    auto sh2 = op(many, QStringLiteral("shuffle-lines"), 0, 0, 42);
    QStringList shuffled = applied(many, sh1).split(nl);
    shuffled.sort();
    check(shuffled.join(nl) == many
              && applied(many, sh1) == applied(many, sh2)
              && applied(many, sh1) != many,
          "shuffle permutation, seeded");

    // Sort by last word, stable.
    r = op(QStringLiteral("the cat\na dog\nmy cat"),
           QStringLiteral("sort-last-word"));
    check(applied(QStringLiteral("the cat\na dog\nmy cat"), r)
              == QStringLiteral("the cat\nmy cat\na dog"),
          "sort by last word stable");

    // Collapse spaces keeps indent.
    r = op(QStringLiteral("  a   b\tc  \nd    e"),
           QStringLiteral("collapse-spaces"));
    check(applied(QStringLiteral("  a   b\tc  \nd    e"), r)
              == QStringLiteral("  a b c\nd e"),
          "collapse spaces");

    // Identifier cases from words, humps and separators.
    check(op(QStringLiteral("hello world"), QStringLiteral("identifier-camel"), 0, 11)
                  .replacement
              == QStringLiteral("helloWorld"),
          "camelCase");
    check(op(QStringLiteral("helloWorld-now"),
              QStringLiteral("identifier-snake"), 0, 14)
                  .replacement
              == QStringLiteral("hello_world_now"),
          "snake_case from humps");
    check(op(QStringLiteral("Hello World"),
              QStringLiteral("identifier-kebab"), 0, 11)
                  .replacement
              == QStringLiteral("hello-world"),
          "kebab-case");
    check(op(QStringLiteral("hello world"),
              QStringLiteral("identifier-pascal"), 0, 11)
                  .replacement
              == QStringLiteral("HelloWorld"),
          "PascalCase");
    check(!op(QStringLiteral("   "), QStringLiteral("identifier-camel"), 1, 1)
               .ok,
          "identifier no word refused");
    // An acronym run ends before the capital that starts the
    // next word: XMLHttpRequest is XML + Http + Request, not
    // XMLhttp + Request.
    check(op(QStringLiteral("XMLHttpRequest"),
             QStringLiteral("identifier-snake"), 0, 14)
                  .replacement
              == QStringLiteral("xml_http_request"),
          "snake_case splits acronym from following word");
    check(op(QStringLiteral("parseXMLFile"),
             QStringLiteral("identifier-kebab"), 0, 12)
                  .replacement
              == QStringLiteral("parse-xml-file"),
          "kebab-case splits trailing acronym word");
    check(op(QStringLiteral("getHTTPResponseCode"),
             QStringLiteral("identifier-camel"), 0, 19)
                  .replacement
              == QStringLiteral("getHttpResponseCode"),
          "camelCase splits acronym from following word");
    check(op(QStringLiteral("XMLParser"),
             QStringLiteral("identifier-pascal"), 0, 9)
                  .replacement
              == QStringLiteral("XmlParser"),
          "PascalCase splits acronym from following word");

    // Slugify folds accents.
    r = op(QString::fromUtf8("Héllo, Wörld! 2026"),
           QStringLiteral("slugify"));
    check(r.replacement == QStringLiteral("hello-world-2026"),
          "slugify accents");

    // Surround wrap, unwrap inside, unwrap outside, word scope.
    r = op(QStringLiteral("say hi now"), QStringLiteral("surround"),
           4, 6, 0, QStringLiteral("(|)"));
    check(applied(QStringLiteral("say hi now"), r)
              == QStringLiteral("say (hi) now")
              && r.selectionStart == 5 && r.selectionEnd == 7,
          "surround parens keeps selection");
    check(op(QStringLiteral("(hi)"), QStringLiteral("surround"),
             0, 4, 0, QStringLiteral("(|)"))
                  .replacement
              == QStringLiteral("hi"),
          "surround unwrap inside");
    check(applied(QStringLiteral("(hi)"),
                  op(QStringLiteral("(hi)"),
                     QStringLiteral("surround"), 1, 3, 0,
                     QStringLiteral("(|)")))
              == QStringLiteral("hi"),
          "surround unwrap outside");
    r = op(QStringLiteral("a **bold** b"), QStringLiteral("surround"),
           4, 8, 0, QStringLiteral("**|**"));
    check(applied(QStringLiteral("a **bold** b"), r)
              == QStringLiteral("a bold b"),
          "surround markdown bold unwrap");

    // HTML escape toggle both ways, numeric entities.
    r = op(QStringLiteral("<a href=\"x\">&"),
           QStringLiteral("html-escape"));
    check(r.replacement
              == QStringLiteral("&lt;a href=&quot;x&quot;&gt;&amp;"),
          "html escape");
    check(op(r.replacement, QStringLiteral("html-escape")).replacement
              == QStringLiteral("<a href=\"x\">&"),
          "html unescape round-trips");
    check(op(QStringLiteral("&#65;&#x42;"),
             QStringLiteral("html-escape"))
                  .replacement
              == QStringLiteral("AB"),
          "html numeric entities");

    // JSON string toggle.
    r = op(QStringLiteral("say \"hi\"\nbye"),
           QStringLiteral("json-string"));
    check(r.replacement
              == QStringLiteral("say \\\"hi\\\"\\nbye"),
          "json string escape");
    check(op(r.replacement, QStringLiteral("json-string")).replacement
              == QStringLiteral("say \"hi\"\nbye"),
          "json string unescape round-trips");
    check(!op(QStringLiteral("bad \\q escape"),
              QStringLiteral("json-string"))
               .ok,
          "json bad escape refused");

    // Unicode escape toggle (surrogate pair survives).
    const QString emoji = QString::fromUtf8("a\xF0\x9F\x98\x80z");
    r = op(emoji, QStringLiteral("unicode-escape"));
    check(r.replacement
              == QStringLiteral("a\\ud83d\\ude00z"),
          "unicode escape");
    check(op(r.replacement, QStringLiteral("unicode-escape"))
                  .replacement
              == emoji,
          "unicode unescape round-trips");

    // Hex toggle.
    r = op(QStringLiteral("hi!"), QStringLiteral("hex-toggle"));
    check(r.replacement == QStringLiteral("686921"), "hex encode");
    check(op(r.replacement, QStringLiteral("hex-toggle")).replacement
              == QStringLiteral("hi!"),
          "hex decode round-trips");
    check(!op(QStringLiteral("fffe"), QStringLiteral("hex-toggle")).ok,
          "hex non-UTF8 refused");

    // ROT13 is its own inverse.
    r = op(QStringLiteral("Hello, World!"), QStringLiteral("rot13"));
    check(r.replacement == QStringLiteral("Uryyb, Jbeyq!")
              && op(r.replacement, QStringLiteral("rot13")).replacement
                     == QStringLiteral("Hello, World!"),
          "rot13");

    // Table: TSV -> markdown -> TSV; CSV; single column refused.
    const QString tsv = QStringLiteral("name\tage\nAda\t36\nBo\t7");
    r = op(tsv, QStringLiteral("table-convert"));
    check(r.replacement
              == QStringLiteral("| name | age |\n| --- | --- |\n"
                                "| Ada | 36 |\n| Bo | 7 |"),
          "tsv to markdown table");
    check(op(r.replacement, QStringLiteral("table-convert"))
                  .replacement
              == tsv,
          "markdown table back to tsv");
    check(op(QStringLiteral("a,b\n1,2"), QStringLiteral("table-convert"))
                  .replacement
                  .contains(QStringLiteral("| a | b |")),
          "csv to markdown table");
    check(!op(QStringLiteral("just\nwords"),
              QStringLiteral("table-convert"))
               .ok,
          "single column refused");
    // A cell pipe is escaped in the Markdown table and must
    // read back as one cell, not split in two (batch568).
    const QString pipeTsv = QStringLiteral(
        "name\tnote\nAda\ta|b\nBo\tend|");
    check(op(op(pipeTsv, QStringLiteral("table-convert"))
                 .replacement,
             QStringLiteral("table-convert"))
                  .replacement
              == pipeTsv,
          "escaped pipe cells round-trip");
    // Quoted CSV fields (batch1053): a comma or doubled quote
    // inside quotes is cell text, not a separator/quote pair,
    // and quoted edge spaces survive; naive split tore these.
    check(op(QStringLiteral("name,note\n\"Smith, John\",\"said \"\"hi\"\"\""),
             QStringLiteral("table-convert"))
                  .replacement
              == QStringLiteral("| name | note |\n| --- | --- |\n"
                                "| Smith, John | said \"hi\" |"),
          "quoted csv comma and doubled quotes");
    check(op(QStringLiteral("a,b\n\" x \",2"),
             QStringLiteral("table-convert"))
                  .replacement
                  .contains(QStringLiteral("|  x  | 2 |")),
          "quoted csv edge spaces kept");
    check(op(QStringLiteral("a,b\n\"one\ntwo\",2"),
             QStringLiteral("table-convert"))
                  .replacement
                  .contains(QStringLiteral("| one<br>two | 2 |")),
          "quoted csv embedded newline");
    check(!op(QStringLiteral("a,b\n\"unterminated,2"),
              QStringLiteral("table-convert"))
               .ok,
          "unterminated csv quote refused");

    // Epoch <-> ISO (seconds, milliseconds, naive as UTC).
    check(op(QStringLiteral("1700000000"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("2023-11-14T22:13:20Z"),
          "epoch seconds to ISO");
    check(op(QStringLiteral("1700000000000"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("2023-11-14T22:13:20Z"),
          "epoch millis to ISO");
    check(op(QStringLiteral("2023-11-14T22:13:20Z"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("1700000000"),
          "ISO to epoch");
    check(!op(QStringLiteral("next tuesday"),
              QStringLiteral("epoch-convert"))
               .ok,
          "epoch garbage refused");
    // Batch648: a huge plain number must be refused, never cast
    // double->qint64 out of range (UB) or shown as a fake date;
    // fractional seconds must survive both directions.
    check(!op(QStringLiteral("999999999999999999999999"),
              QStringLiteral("epoch-convert"))
               .ok,
          "epoch huge millis refused");
    check(!op(QStringLiteral("-999999999999999999999999"),
              QStringLiteral("epoch-convert"))
               .ok,
          "epoch huge negative refused");
    check(!op(QString(400, QLatin1Char('9')),
              QStringLiteral("epoch-convert"))
               .ok,
          "epoch overflow-to-inf refused");
    check(op(QStringLiteral("1700000000.5"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("2023-11-14T22:13:20.500Z"),
          "epoch fractional seconds kept");
    check(op(QStringLiteral("2023-11-14T22:13:20.500Z"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("1700000000.500"),
          "ISO fractional to epoch seconds");
    check(op(QStringLiteral("1969-12-31T23:59:59.500Z"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("-0.500"),
          "ISO negative fractional to epoch seconds");
    check(op(QStringLiteral("-0.5"),
             QStringLiteral("epoch-convert"))
                  .replacement
              == QStringLiteral("1969-12-31T23:59:59.500Z"),
          "epoch negative fractional kept");

    // Colour both ways, short hex, alpha.
    check(op(QStringLiteral("#3a7bd5"), QStringLiteral("color-convert"))
                  .replacement
              == QStringLiteral("rgb(58, 123, 213)"),
          "hex colour to rgb");
    check(op(QStringLiteral("rgb(58, 123, 213)"),
             QStringLiteral("color-convert"))
                  .replacement
              == QStringLiteral("#3a7bd5"),
          "rgb to hex colour");
    check(op(QStringLiteral("#f00"), QStringLiteral("color-convert"))
                  .replacement
              == QStringLiteral("rgb(255, 0, 0)"),
          "short hex colour");
    check(op(QStringLiteral("rgba(255, 0, 0, 0.50)"),
             QStringLiteral("color-convert"))
                  .replacement
              == QStringLiteral("#ff000080"),
          "rgba alpha to hex");
    check(!op(QStringLiteral("purple"), QStringLiteral("color-convert"))
               .ok,
          "colour name refused honestly");

    // Maths: precedence, power assoc, functions, errors.
    check(op(QStringLiteral("2 + 3 * 4"), QStringLiteral("math-eval"))
                  .replacement
              == QStringLiteral("14"),
          "math precedence");
    check(op(QStringLiteral("2^3^2"), QStringLiteral("math-eval"))
                  .replacement
              == QStringLiteral("512"),
          "math power right-assoc");
    check(op(QStringLiteral("sqrt(16) + max(1, 9)"),
             QStringLiteral("math-eval"))
                  .replacement
              == QStringLiteral("13"),
          "math functions");
    check(op(QStringLiteral("10 / 4"), QStringLiteral("math-eval"))
                  .replacement
              == QStringLiteral("2.5"),
          "math decimal trim");
    check(!op(QStringLiteral("1/0"), QStringLiteral("math-eval")).ok,
          "math division by zero refused");
    check(!op(QStringLiteral("system(1)"), QStringLiteral("math-eval"))
               .ok,
          "math unknown function refused");
    check(!op(QStringLiteral("2 +"), QStringLiteral("math-eval")).ok,
          "math trailing operator refused");
    // batch408: unbounded parser recursion crashed the editor
    // on a deeply nested selection; it must error, not crash,
    // while ordinary nesting and long flat input still work.
    check(op(QString(50, QLatin1Char('(')) + QStringLiteral("1")
                 + QString(50, QLatin1Char(')')),
             QStringLiteral("math-eval"))
                  .replacement
              == QStringLiteral("1"),
          "math 50 nested parentheses still evaluate");
    check(!op(QString(200000, QLatin1Char('-'))
                  + QStringLiteral("1"),
              QStringLiteral("math-eval"))
               .ok,
          "math 200k unary signs refused, no crash");
    check(!op(QString(200000, QLatin1Char('('))
                  + QStringLiteral("1")
                  + QString(200000, QLatin1Char(')')),
              QStringLiteral("math-eval"))
               .ok,
          "math 200k nested parentheses refused, no crash");
    {
        QString power = QStringLiteral("1");
        for (int i = 0; i < 200000; ++i)
            power += QStringLiteral("^1");
        check(!op(power, QStringLiteral("math-eval")).ok,
              "math 200k power chain refused, no crash");
        QString fn;
        for (int i = 0; i < 5000; ++i)
            fn += QStringLiteral("sqrt(");
        fn += QStringLiteral("1") + QString(5000, QLatin1Char(')'));
        check(!op(fn, QStringLiteral("math-eval")).ok,
              "math 5k nested functions refused, no crash");
        QString flat = QStringLiteral("1");
        for (int i = 0; i < 5000; ++i)
            flat += QStringLiteral("+1");
        check(op(flat, QStringLiteral("math-eval")).replacement
                  == QStringLiteral("5001"),
              "math long flat expression still evaluates");
    }

    // Matching bracket.
    const QString brackets = QStringLiteral("a(b[c]d)e");
    check(matchingBracket(brackets, 1) == 7, "match open paren");
    check(matchingBracket(brackets, 5) == 3, "match close bracket");
    check(matchingBracket(brackets, 2) == 7,
          "match from just after bracket");
    check(matchingBracket(brackets, 0) == -1, "no bracket no match");
    check(matchingBracket(QStringLiteral("(unclosed"), 0) == -1,
          "unclosed no match");

    // Expand selection steps outward.
    const QString prose =
        QStringLiteral("First sentence here. Second one follows!\n\n"
                       "New paragraph (with brackets) inside.");
    Range cur{7, 7};
    cur = expandSelection(prose, cur.start, cur.end);
    check(prose.mid(cur.start, cur.end - cur.start)
              == QStringLiteral("sentence"),
          "expand to word");
    cur = expandSelection(prose, cur.start, cur.end);
    check(prose.mid(cur.start, cur.end - cur.start)
              == QStringLiteral("First sentence here."),
          "expand to sentence");
    cur = expandSelection(prose, cur.start, cur.end);
    check(prose.mid(cur.start, cur.end - cur.start)
              == QStringLiteral(
                     "First sentence here. Second one follows!"),
          "expand to paragraph");
    const int inside = int(prose.indexOf(QStringLiteral("brackets")));
    cur = expandSelection(prose, inside, inside + 8);
    check(prose.mid(cur.start, cur.end - cur.start)
              == QStringLiteral("with brackets"),
          "expand to bracket contents");
    cur = expandSelection(prose, cur.start, cur.end);
    check(prose.mid(cur.start, cur.end - cur.start)
              == QStringLiteral("(with brackets)"),
          "expand to bracket pair");
    cur = expandSelection(prose, 0, int(prose.size()));
    check(cur.start == 0 && cur.end == prose.size(),
          "expand at document stays");

    // Bracket balance.
    check(bracketBalance(QStringLiteral("a(b[c]{d})e")).balanced
              && bracketBalance(QStringLiteral("a(b[c]{d})e")).pairs
                     == 3,
          "balanced brackets");
    auto bad = bracketBalance(QStringLiteral("ok\n(a]"));
    check(!bad.balanced && bad.line == 2, "mismatched bracket line");
    bad = bracketBalance(QStringLiteral("x\ny\n(z"));
    check(!bad.balanced && bad.line == 3
              && bad.error.contains(QStringLiteral("unclosed")),
          "unclosed bracket line");

    // Extraction: dedupe, trailing punctuation, TODO lines.
    const QString mixed = QStringLiteral(
        "See https://example.com/a, and https://example.com/a.\n"
        "Mail ada@example.org please.\n"
        "// TODO: ship it\n"
        "FIXME later");
    const auto items = extractItems(mixed);
    check(items.size() == 4, "extract count deduped");
    check(items[0].kind == QStringLiteral("url")
              && items[0].label
                     == QStringLiteral("https://example.com/a"),
          "extract url trimmed");
    check(items[1].kind == QStringLiteral("email")
              && items[1].line == 2,
          "extract email line");
    check(items[2].kind == QStringLiteral("todo")
              && items[3].label == QStringLiteral("FIXME later"),
          "extract todo/fixme");

    // Indentation detection.
    check(detectIndentation(QStringLiteral("\ta\n\tb")).kind
              == QStringLiteral("tabs"),
          "indent tabs");
    auto ind = detectIndentation(
        QStringLiteral("  a\n    b\n  c"));
    check(ind.kind == QStringLiteral("spaces") && ind.width == 2,
          "indent spaces width 2");
    check(detectIndentation(QStringLiteral("\ta\n  b")).kind
              == QStringLiteral("mixed"),
          "indent mixed");
    check(detectIndentation(QStringLiteral("a\nb")).kind
              == QStringLiteral("none"),
          "indent none");

    // Readability: simple text scores easier than dense text.
    const auto easy = readability(QStringLiteral(
        "The cat sat. The dog ran. We had fun."));
    const auto dense = readability(QStringLiteral(
        "Notwithstanding the aforementioned considerations, "
        "institutional representatives subsequently communicated "
        "comprehensive recommendations regarding administrative "
        "restructuring."));
    check(easy.ok && dense.ok && easy.flesch > dense.flesch
              && easy.grade < dense.grade,
          "readability ordering");
    check(!readability(QString()).ok, "readability empty not ok");

    // Spell suggestion parsing (aspell/hunspell pipe mode).
    check(parseSpellSuggestions(QStringLiteral(
              "@(#) International Ispell Version 3.1.20\n"
              "& teh 3 0: the, tea, tech\n"))
              == QStringList({QStringLiteral("the"),
                              QStringLiteral("tea"),
                              QStringLiteral("tech")}),
          "parse suggestions");
    check(parseSpellSuggestions(QStringLiteral("# xyzzy 0\n"))
              .isEmpty(),
          "parse no suggestions");
    check(parseSpellSuggestions(QStringLiteral("*\n")).isEmpty(),
          "parse correct word");

    // Comment tokens by extension.
    check(commentTokenForPath(QStringLiteral("a.py"))
              == QStringLiteral("#")
              && commentTokenForPath(QStringLiteral("a.cpp"))
                     == QStringLiteral("//")
              && commentTokenForPath(QStringLiteral("a.sql"))
                     == QStringLiteral("--")
              && commentTokenForPath(QStringLiteral("a.md")).isEmpty()
              && commentTokenForPath(QStringLiteral("README")).isEmpty(),
          "comment tokens");

    check(!loremIpsum().isEmpty()
              && loremIpsum().startsWith(QStringLiteral("Lorem")),
          "lorem ipsum");
    check(!op(QStringLiteral("x"), QStringLiteral("nope")).ok,
          "unknown op refused");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
