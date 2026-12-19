// Harness for Sharing & Permissions bit rules (src/permissions.*).
#include "permissions.h"
#include <QCoreApplication>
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

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace FilePermissions;

    expect(has(0644, "owner", "read") && has(0644, "owner", "write")
               && !has(0644, "owner", "execute"),
           "0644 owner rw-");
    expect(has(0644, "group", "read") && !has(0644, "group", "write"),
           "0644 group r--");
    expect(has(0755, "everyone", "execute")
               && !has(0755, "everyone", "write"),
           "0755 everyone r-x");
    expect(!has(0755, "nobody", "read") && !has(0755, "owner", "fly"),
           "unknown who/kind has nothing");

    expect(withBit(0644, "group", "write", true) == 0664,
           "group write on");
    expect(withBit(0664, "group", "write", false) == 0644,
           "group write off");
    expect(withBit(0600, "everyone", "read", true) == 0604,
           "everyone read on");
    expect(withBit(0644, "owner", "read", true) == 0644,
           "already-on is unchanged");
    // Special bits survive every toggle.
    expect(withBit(04755, "group", "write", true) == 04775,
           "setuid preserved");
    expect(withBit(02755, "owner", "execute", false) == 02655,
           "setgid preserved");
    expect(withBit(01777, "everyone", "write", false) == 01775,
           "sticky preserved");
    expect(withBit(0644, "bogus", "read", true) == 0644,
           "unknown who unchanged");
    expect(withBit(0644, "owner", "bogus", true) == 0644,
           "unknown kind unchanged");

    expectStr(accessLabel(0600, "owner"), "Read & Write", "owner label");
    expectStr(accessLabel(0644, "group"), "Read only", "group label");
    expectStr(accessLabel(0622, "everyone"), "Write only",
              "everyone write-only label");
    expectStr(accessLabel(0600, "everyone"), "No Access",
              "everyone no-access label");
    expectStr(accessLabel(0700, "owner"), "Read & Write",
              "execute does not change access words");

    expectStr(symbolic(0755), "rwxr-xr-x", "symbolic 755");
    expectStr(symbolic(0644), "rw-r--r--", "symbolic 644");
    expectStr(symbolic(0000), "---------", "symbolic 000");
    expectStr(symbolic(04755), "rwsr-xr-x", "symbolic setuid");
    expectStr(symbolic(04644), "rwSr--r--", "symbolic setuid no-exec");
    expectStr(symbolic(01777), "rwxrwxrwt", "symbolic sticky");
    expectStr(symbolic(01766), "rwxrw-rwT", "symbolic sticky no-exec");
    expectStr(symbolic(0100644), "rw-r--r--", "file-type bits masked");

    expectStr(octal(0755), "755", "octal 755");
    expectStr(octal(0644), "644", "octal 644");
    expectStr(octal(0007), "007", "octal pads");
    expectStr(octal(04755), "4755", "octal keeps special digit");
    expectStr(octal(0), "000", "octal zero");

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
