// Backend batch543: /etc/os-release value parsing. The old inline
// parser only stripped double quotes, so a spec-legal single-quoted
// ID='glassos' never equalled "glassos" (About reported a dev host
// on Vision OS itself) and backslash escapes inside double quotes
// were shown literally in NAME/PRETTY_NAME/BUILD_ID.
#include "../src/osrelease.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
static QString v(const QString& text, const QString& key) {
    return parseOsRelease(text).value(key);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // The defect: single-quoted values are spec-legal os-release.
    check("single-quoted ID", v(QStringLiteral("ID='glassos'\n"),
                                QStringLiteral("ID"))
                              == QStringLiteral("glassos"));
    check("single-quoted NAME with spaces",
          v(QStringLiteral("NAME='Vision OS'\n"), QStringLiteral("NAME"))
              == QStringLiteral("Vision OS"));
    check("single quotes keep backslash literal",
          v(QStringLiteral("PRETTY_NAME='Vision \\OS'\n"),
            QStringLiteral("PRETTY_NAME"))
              == QStringLiteral("Vision \\OS"));
    // Double-quoted escapes: \" \\ \$ \` are unescaped, others kept.
    check("double-quoted escaped quote",
          v(QStringLiteral("NAME=\"Vision \\\"OS\\\"\"\n"),
            QStringLiteral("NAME"))
              == QStringLiteral("Vision \"OS\""));
    check("double-quoted escaped backslash/dollar/backtick",
          v(QStringLiteral("BUILD_ID=\"a\\\\b\\$c\\`d\"\n"),
            QStringLiteral("BUILD_ID"))
              == QStringLiteral("a\\b$c`d"));
    check("double-quoted other backslash kept",
          v(QStringLiteral("NAME=\"C:\\Vision\"\n"), QStringLiteral("NAME"))
              == QStringLiteral("C:\\Vision"));
    // Behaviour that already worked must not move.
    check("plain unquoted", v(QStringLiteral("ID=glassos\n"),
                              QStringLiteral("ID"))
                            == QStringLiteral("glassos"));
    check("double-quoted plain",
          v(QStringLiteral("PRETTY_NAME=\"Vision OS 0.1.0\"\n"),
            QStringLiteral("PRETTY_NAME"))
              == QStringLiteral("Vision OS 0.1.0"));
    check("value containing equals",
          v(QStringLiteral("BUILD_ID=726.1=extra\n"),
            QStringLiteral("BUILD_ID"))
              == QStringLiteral("726.1=extra"));
    check("empty value", parseOsRelease(QStringLiteral("BUILD_ID=\n"))
                             .contains(QStringLiteral("BUILD_ID")));
    check("duplicate key last wins",
          v(QStringLiteral("ID=other\nID=glassos\n"), QStringLiteral("ID"))
              == QStringLiteral("glassos"));
    // Robustness around the edges of a real file.
    check("CRLF + BOM",
          v(QStringLiteral("\uFEFFID='glassos'\r\nNAME=\"Vision OS\"\r\n"),
            QStringLiteral("ID"))
              == QStringLiteral("glassos"));
    check("comment and blank lines skipped",
          !parseOsRelease(QStringLiteral("# ID=wrong\n\nID=glassos\n"))
               .contains(QStringLiteral("# ID"))
              && v(QStringLiteral("# ID=wrong\n\nID=glassos\n"),
                   QStringLiteral("ID"))
                     == QStringLiteral("glassos"));
    check("spaces around equals tolerated",
          v(QStringLiteral("ID = 'glassos' \n"), QStringLiteral("ID"))
              == QStringLiteral("glassos"));
    check("unterminated quote kept raw, no crash",
          v(QStringLiteral("NAME='Vision OS\n"), QStringLiteral("NAME"))
              == QStringLiteral("'Vision OS"));
    check("no-equals line ignored",
          parseOsRelease(QStringLiteral("garbage\nID=glassos\n")).size()
              == 1);
    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
