// Batch511: shell fixture env hooks honoured only under
// GLASS_SHELL_TEST_HARNESS=1 with canonical temp paths.
#include "trustedtool.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
static int fails = 0;
static void expect(bool c, const char* w) {
    std::printf("%s %s\n", c ? "PASS" : "FAIL", w);
    if (!c) ++fails;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString root = tmp.path() + "/fixture";
    QDir().mkpath(root);
    QFile f(root + "/mounts");
    f.open(QIODevice::WriteOnly); f.write("x\n"); f.close();
    const QString fb = QStringLiteral("/real/fallback");
    qputenv("GLASS_SHELL_CONFIG_ROOT", root.toUtf8());
    qputenv("GLASS_SHELL_MOUNTS", (root + "/mounts").toUtf8());
    qputenv("GLASS_SHELL_SHARING_FIXTURE", "1");
    qunsetenv("GLASS_SHELL_TEST_HARNESS");
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb) == fb,
           "no-harness root ignored");
    expect(GlassTrusted::fixtureFile("GLASS_SHELL_MOUNTS", fb) == fb,
           "no-harness file ignored");
    expect(GlassTrusted::sharingFixture() == -1,
           "no-harness sharing ignored");
    qputenv("GLASS_SHELL_TEST_HARNESS", "1");
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb)
               == QFileInfo(root).canonicalFilePath(),
           "harness temp root honoured");
    expect(GlassTrusted::fixtureFile("GLASS_SHELL_MOUNTS", fb)
               == QFileInfo(root + "/mounts").canonicalFilePath(),
           "harness temp file honoured");
    expect(GlassTrusted::sharingFixture() == 1,
           "harness sharing honoured");
    // Symlink escaping temp to home is refused.
    // Non-temp target (test HOME itself may live under /tmp).
    const QString homeFix = QStringLiteral("/usr/share");
    QFile::link(homeFix, tmp.path() + "/escape");
    qputenv("GLASS_SHELL_CONFIG_ROOT",
            (tmp.path() + "/escape").toUtf8());
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb) == fb,
           "symlink escape refused");
    qputenv("GLASS_SHELL_CONFIG_ROOT", homeFix.toUtf8());
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb) == fb,
           "non-temp root refused");
    qputenv("GLASS_SHELL_CONFIG_ROOT", "/nonexistent-xyz");
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb) == fb,
           "missing root refused");
    qputenv("GLASS_SHELL_CONFIG_ROOT",
            (tmp.path() + "/not-yet-created/sub").toUtf8());
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb)
               == QFileInfo(tmp.path()).canonicalFilePath()
                      + "/not-yet-created/sub",
           "harness not-yet-created temp root honoured");
    qputenv("GLASS_SHELL_CONFIG_ROOT", "/usr/share/not-yet-created");
    expect(GlassTrusted::fixtureRoot("GLASS_SHELL_CONFIG_ROOT", fb) == fb,
           "not-yet-created non-temp root refused");
    std::printf(fails ? "RESULT FAIL %d\n" : "RESULT PASS\n", fails);
    return fails ? 1 : 0;
}
