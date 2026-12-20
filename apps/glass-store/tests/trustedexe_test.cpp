// Standalone harness for trusted executable resolution
// (src/trustedexe.h): PATH shadows (~/.local/bin, /tmp) must never
// stand in for pkexec/pacman/flatpak, only absolute executables in
// trusted system dirs resolve, and the pkexec environment carries
// no loader/interpreter hooks.
// Build: cmake -DGLASS_STORE_TESTS=ON .. && ctest -R trustedexe
#include "trustedexe.h"
#include <QDir>
#include <QFile>
#include <cstdio>

using namespace StoreTrusted;
static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    // Trusted dirs are system dirs only: no /usr/local, no home.
    CHECK(trustedPath() == QStringLiteral("/usr/sbin:/usr/bin:/sbin:/bin"));
    CHECK(inTrustedDir(QStringLiteral("/usr/bin/pacman")));
    CHECK(inTrustedDir(QStringLiteral("/bin/sh")));
    CHECK(!inTrustedDir(QStringLiteral("/usr/local/bin/pacman")));
    CHECK(!inTrustedDir(QDir::homePath()
                          + QStringLiteral("/.local/bin/pacman")));
    CHECK(!inTrustedDir(QStringLiteral("/tmp/pkexec")));
    CHECK(!inTrustedDir(QStringLiteral("/var/tmp/pkexec")));
    CHECK(!inTrustedDir(QStringLiteral("/dev/shm/pkexec")));

    // A PATH shadow never resolves: plant fake pkexec/pacman in a
    // temp dir, put it first in PATH, and confirm resolution still
    // returns only a trusted absolute path (or empty), never the
    // shadow. (Settings' temp-dir harness fallback is NOT ported.)
    const QString shadowDir = QDir::tempPath()
        + QStringLiteral("/glass-store-trustedexe-test");
    QDir().mkpath(shadowDir);
    for (const QString& name : {QStringLiteral("pkexec"),
                                QStringLiteral("pacman"),
                                QStringLiteral("flatpak"),
                                QStringLiteral("yay"),
                                QStringLiteral("paru")}) {
        QFile f(shadowDir + QLatin1Char('/') + name);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write("#!/bin/sh\nexit 0\n");
            f.close();
            f.setPermissions(QFileDevice::ReadOwner
                             | QFileDevice::WriteOwner
                             | QFileDevice::ExeOwner);
        }
    }
    qputenv("PATH", (shadowDir + QStringLiteral(":")
                     + qEnvironmentVariable("PATH")).toUtf8());
    for (const QString& name : {QStringLiteral("pkexec"),
                                QStringLiteral("pacman"),
                                QStringLiteral("flatpak"),
                                QStringLiteral("yay"),
                                QStringLiteral("paru")}) {
        const QString resolved = trustedExe(name);
        CHECK(!resolved.startsWith(shadowDir));
        CHECK(resolved.isEmpty() || isTrustedExePath(resolved));
    }
    // sh exists in a trusted dir on any Linux system.
    CHECK(isTrustedExePath(trustedExe(QStringLiteral("sh"))));
    // A tool that exists only as the shadow refuses (empty).
    CHECK(trustedExe(QStringLiteral("glass-store-no-such-tool-xyz"))
              .isEmpty());

    // Absolute paths: trusted+executable only.
    CHECK(isTrustedExePath(trustedExe(QStringLiteral("sh"))));
    CHECK(!isTrustedExePath(shadowDir + QStringLiteral("/pkexec")));
    CHECK(trustedExe(shadowDir + QStringLiteral("/pkexec")).isEmpty());
    CHECK(trustedExe(QStringLiteral("relative/pacman")).isEmpty());
    CHECK(trustedExe(QString()).isEmpty());
    CHECK(!isTrustedExePath(QStringLiteral("pacman")));
    CHECK(!isTrustedExePath(QString()));

    // Sanitized pkexec env: fixed PATH, no loader/interpreter hooks
    // even when the session environment carries them.
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qputenv("LD_LIBRARY_PATH", "/tmp/evil");
    qputenv("PYTHONPATH", "/tmp/evil");
    const QProcessEnvironment env = sanitizedPkexecEnv();
    CHECK(env.value(QStringLiteral("PATH")) == trustedPath());
    CHECK(!env.contains(QStringLiteral("LD_PRELOAD")));
    CHECK(!env.contains(QStringLiteral("LD_LIBRARY_PATH")));
    CHECK(!env.contains(QStringLiteral("PYTHONPATH")));
    CHECK(!env.contains(QStringLiteral("HOME")));

    // Sanitized tool env (side procs): hooks stripped, trusted
    // dirs first in PATH, session keys like HOME preserved.
    qputenv("LD_AUDIT", "/tmp/evil.so");
    qputenv("NODE_OPTIONS", "--require=/tmp/evil.js");
    const QProcessEnvironment toolEnv = sanitizedToolEnv();
    CHECK(toolEnv.value(QStringLiteral("PATH"))
              .startsWith(trustedPath() + QLatin1Char(':')));
    CHECK(!toolEnv.contains(QStringLiteral("LD_PRELOAD")));
    CHECK(!toolEnv.contains(QStringLiteral("LD_LIBRARY_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("LD_AUDIT")));
    CHECK(!toolEnv.contains(QStringLiteral("PYTHONPATH")));
    CHECK(!toolEnv.contains(QStringLiteral("NODE_OPTIONS")));
    CHECK(toolEnv.contains(QStringLiteral("HOME")));

    std::printf("trustedexe: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
