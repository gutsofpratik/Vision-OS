// Harness for Sample Process parsers (src/sample.*).
#include "sample.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectStr(const QString& got, const QString& want,
                      const char* what) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}
// Build a stat line: pid (comm) then fields 3..52; utime/stime at
// overall 14/15, processor at 39.
static QByteArray statLine(const char* comm, char state,
                           qint64 utime, qint64 stime, int cpu) {
    QStringList f;
    f << QString(state);                 // 3 state
    for (int i = 4; i <= 52; ++i) {
        if (i == 14) f << QString::number(utime);
        else if (i == 15) f << QString::number(stime);
        else if (i == 39) f << QString::number(cpu);
        else f << QStringLiteral("0");
    }
    return QStringLiteral("123 (%1) %2")
        .arg(QString::fromLatin1(comm), f.join(QLatin1Char(' ')))
        .toLatin1();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace ProcSample;

    QString state; qint64 ticks = -1; int cpu = -1;
    expect(parseStat(statLine("worker", 'R', 100, 50, 3),
                     &state, &ticks, &cpu),
           "plain stat parses");
    expect(state == "R" && ticks == 150 && cpu == 3,
           "state/ticks/processor read");
    expect(parseStat(statLine("my (odd) proc", 'S', 7, 8, 0),
                     &state, &ticks, &cpu)
               && state == "S" && ticks == 15 && cpu == 0,
           "comm with spaces and parens parses");
    expect(parseStat(statLine("x", 'D', 0, 0, 15), &state, &ticks, &cpu)
               && state == "D" && cpu == 15,
           "disk-sleep on CPU 15");
    expect(!parseStat(QByteArray("no parens here"), &state, &ticks, &cpu),
           "malformed stat refused");
    expect(!parseStat(QByteArray("1 (x) R 2 3"), &state, &ticks, &cpu),
           "truncated stat refused");
    expect(parseStat(statLine("x", 'S', 1, 2, 0), nullptr, nullptr,
                     nullptr),
           "null out-params tolerated");

    expectStr(wchanLabel("futex_wait_queue"), "futex_wait_queue",
              "real wchan kept");
    expectStr(wchanLabel("0"), "—", "wchan 0 is dash");
    expectStr(wchanLabel("-"), "—", "wchan - is dash");
    expectStr(wchanLabel("  "), "—", "wchan blank is dash");
    expectStr(wchanLabel(" do_sys_poll \n"), "do_sys_poll",
              "wchan trimmed");

    expectStr(syscallLabel("running"), "running", "running kept");
    expectStr(syscallLabel("202 0x1 0x2 0x3"), "syscall 202",
              "syscall number read");
    expectStr(syscallLabel("-1 0x0 0x0"), "—",
              "syscall -1 is not reported");
    expectStr(syscallLabel(""), "—", "syscall blank is dash");
    expectStr(syscallLabel("garbage"), "—", "syscall junk is dash");

    auto row = [](const char* st) {
        return QVariantMap{{QStringLiteral("state"),
                            QString::fromLatin1(st)}};
    };
    expectStr(stateSummary({}), "No threads", "empty summary");
    expectStr(stateSummary({row("R")}), "1 Running", "one running");
    expectStr(stateSummary({row("S"), row("S"), row("R"), row("D")}),
              "1 Running · 2 Sleeping · 1 Disk sleep",
              "running first, then by count");
    expectStr(stateSummary({row("S"), row("S"), row("S")}),
              "3 Sleeping", "all sleeping");
    expectStr(stateSummary({row("Z"), row("Q"), row("")}),
              "1 Q · 1 Unknown · 1 Zombie",
              "unknown codes kept, ties alphabetical");

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
